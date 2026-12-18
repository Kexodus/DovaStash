"""Self-tests of the data checker's rules that need no game files (`esm_dump.py check`; tools/README.md).

Run: python -I tools/tests/test_esm_dump_check.py (ctest --preset core-tests runs it too, as esm_dump_check).
"""
import io
import json
import struct
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import esm_dump as E  # noqa: E402


def template(cell, cells=(), replaces=()):
    return {"$schema": "dovastash-layout-1", "name": "Home", "cell": cell, "cells": list(cells), "replaces": list(replaces)}


def conflicts(files):
    docs = [(Path(f), doc, None) for f, doc in files]
    results = [{"errors": [], "warnings": []} for _ in files]
    E.shipped_template_conflicts(docs, results)
    return [r["errors"] for r in results]


class ProfileLocalization(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.data = self.root / "Data"
        profile = self.root / "profiles" / "Test"
        self.mods = self.root / "mods"
        for folder in (self.data, profile, self.mods / "Patch", self.mods / "Base", self.mods / "Disabled"):
            folder.mkdir(parents=True)
        (self.root / "ModOrganizer.ini").touch()
        (profile / "modlist.txt").write_text("+Patch\n-Disabled\n+Base\n", encoding="utf-8-sig")
        (profile / "plugins.txt").write_text("*Home.esp\n", encoding="utf-8-sig")
        (self.mods / "Base" / "Home.esp").write_bytes(E.HDR.pack(b"TES4", 0, E.TES4_FLAG_LOCALIZED, 0, 0, 0, 0))
        self.archive = self.mods / "Patch" / "HOME.bsa"
        self.archive.touch()
        (self.mods / "Base" / "Home.bsa").touch()
        (self.data / "Home.bsa").touch()
        self.loose(self.mods / "Disabled", "Disabled")

    @staticmethod
    def table(text):
        payload = text.encode() + b"\0"
        return struct.pack("<IIII", 1, len(payload), 7, 0) + payload

    def loose(self, folder, text):
        strings = folder / "strings"
        strings.mkdir(parents=True)
        (strings / "Home_english.STRINGS").write_bytes(self.table(text))

    def cell_name(self):
        args = SimpleNamespace(mo2=self.root, profile="Test", data=self.data, plugins=None,
                               vanilla_only=True, lang="english", add=None)
        plugin, = E.build_load_order(args).plugins
        with plugin._fh, plugin.mm:
            return plugin.lstring(struct.pack("<I", 7))

    def test_archive_winner_is_independent_of_plugin_winner(self):
        with patch.object(E, "_open_bsa") as archive:
            archive.return_value.read.return_value = self.table("Manor")
            self.assertEqual(self.cell_name(), "Manor")
            archive.assert_called_once_with(self.archive)
            archive.return_value.read.assert_called_once_with("strings\\home_english.strings")

    def test_loose_translations_override_archives_and_follow_profile_priority(self):
        self.loose(self.mods / "Base", "Base")
        self.loose(self.mods / "Patch", "Translated")
        with patch.object(E, "_open_bsa") as archive:
            self.assertEqual(self.cell_name(), "Translated")
            self.loose(self.root / "overwrite", "Override")
            self.assertEqual(self.cell_name(), "Override")
            archive.assert_not_called()


class CheckDocuments(unittest.TestCase):
    """The CLI must give every input a JSON result, even when other files are malformed."""

    def check_files(self, docs, success):
        lo = SimpleNamespace(plugins=[], index=lambda kind: {}, cell_record=lambda key: (None, None))
        with TemporaryDirectory() as tmp:
            files = []
            for name, doc in docs.items():
                path = Path(tmp) / (name + ".json")
                path.write_text(json.dumps(doc), encoding="utf-8")
                files.append(path)
            args = SimpleNamespace(files=files, categories=None, kid=None)
            if success:
                report = E.cmd_check(lo, args)
            else:
                stream = io.TextIOWrapper(io.BytesIO(), encoding="utf-8")
                with redirect_stdout(stream), self.assertRaises(SystemExit) as exit_code:
                    E.cmd_check(lo, args)
                self.assertEqual(exit_code.exception.code, 1)
                stream.seek(0)
                report = json.load(stream)
                stream.close()
        self.assertEqual(report["ok"], success)
        self.assertCountEqual([Path(r["file"]).stem for r in report["results"]], docs.keys())
        return {Path(r["file"]).stem: r["errors"] for r in report["results"]}

    def test_invalid_files_have_structured_diagnostics(self):
        schema = {"$schema": "dovastash-categories-1"}
        layout = dict(template("Missing.esp|0x00000001"), master="Missing.esp|0x00000002",
                      requires=["Missing.esp"], containers=[])

        def category(**fields):
            return dict(schema, categories=[dict({"id": "test", "name": "Test"}, **fields)])

        docs = {
            "null": None, "array": ["wrong"], "missing": schema, "entry": dict(schema, categories=[None]),
            "id": category(id="bad id"), "priority": category(priority=True), "match": category(match=None),
            "nested": category(match={"all": [{"any": {"not": {"foo": "bar"}}}]}),
            "formlist": category(match={"formLists": ["not a form"]}),
            "enchanted": category(match={"enchanted": "true"}), "keyword": category(match={"keywordsAny": [False]}),
            "container": dict(layout, containers=[None]), "display": dict(layout, displays=[None]),
            "requires": dict(layout, requires=[42]), "unknown": category(match={"unknownPredicate": "x"}),
            "valid": dict(schema, categories=[]),
        }
        errors = self.check_files(docs, False)
        self.assertEqual(errors.pop("valid"), [])
        for name, diagnostics in errors.items():
            self.assertTrue(diagnostics, name)
        self.assertIn(".all[0].any.not", errors["nested"][0])
        self.assertIn("requires", errors["requires"][0])

    def test_match_accepts_comments_case_and_nested_predicates(self):
        match = {"formTypes": "weap", "_doc": "comment", "$note": 1, "enchanted": True,
                 "any": [{"formTypes": ["WeAp"]}, {"all": {"not": {"weaponTypes": "Bow"}}}]}
        doc = {"$schema": "dovastash-categories-1", "categories": [{"id": "Test.1", "name": "Test", "match": match}]}
        self.assertEqual(self.check_files({"case": doc}, True), {"case": []})
        self.assertEqual(E._category_holds(match), E._category_holds(dict(match, formTypes="WEAP")))


class ShippedTemplateConflicts(unittest.TestCase):
    def test_two_shipped_templates_share_a_cell(self):
        errors = conflicts([("dist/Templates/Vanilla/Lakeview.json", template("HearthFires.esm|0x00002FEC", ["HearthFires.esm|0x00004849"])),
                            ("dist/Templates/Vanilla/LakeviewCellar.json", template("HearthFires.esm|0x00004849"))])
        self.assertEqual(errors[0], [])
        self.assertEqual(len(errors[1]), 1)
        self.assertIn("a home ships as one template", errors[1][0])

    def test_player_templates_may_share_a_cell(self):
        errors = conflicts([("dist/Templates/Vanilla/Breezehome.json", template("Skyrim.esm|0x000165A8")),
                            ("Data/Templates/User/My Breezehome.json", template("Skyrim.esm|0x000165A8"))])
        self.assertEqual(errors, [[], []])

    def test_replaces_a_file_that_still_ships(self):
        errors = conflicts([("dist/Templates/Vanilla/Lakeview.json",
                             template("HearthFires.esm|0x00002FEC", replaces=["Templates/Vanilla/LakeviewCellar.json"])),
                            ("dist/Templates/Vanilla/LakeviewCellar.json", template("HearthFires.esm|0x00004849"))])
        self.assertEqual(errors[0], ["replaces Templates/Vanilla/LakeviewCellar.json, which still ships"])
        self.assertEqual(errors[1], [])

    def test_replaces_a_retired_file(self):
        errors = conflicts([("dist/Templates/Vanilla/Lakeview.json",
                             template("HearthFires.esm|0x00002FEC", replaces=["Templates/Vanilla/LakeviewCellar.json"]))])
        self.assertEqual(errors, [[]])


class LabelForm(unittest.TestCase):
    def test_accepted(self):
        for label in ("Chest", "Chest (by the forge)", "Chest (by the forge, 2)", "Large kitchen sack (second)",
                      "Main hall chest (east)", "Main hall safe (back room)", "Laboratory chest (upgrade)", "Food barrel"):
            self.assertIsNone(E.label_problem(label), label)
        self.assertIsNone(E.label_problem("Bookshelf (Niflholm Mage Hall)", {"Niflholm Mage Hall"}))

    def test_contents_in_parentheses(self):
        self.assertIn("what it holds", E.label_problem("Barrel (food)"))
        self.assertIn("what it holds", E.label_problem("Ingredients cupboard (alchemy corner)"))

    def test_word_ordinal_after_a_comma(self):
        self.assertIn('", 2"', E.label_problem("Main hall display wardrobe (back room, second)"))
        self.assertIn('", 3"', E.label_problem("Chest (by the forge, third)"))

    def test_long_place(self):
        self.assertIn("long for a place", E.label_problem("Chest (in the far corner of the hall)"))

    def test_repeat_without_its_first(self):
        def misses(*labels):
            return E.orphan_ordinals([(f"containers[{i}]", label) for i, label in enumerate(labels)])
        self.assertEqual(misses("Chest", "Chest (second)", "Chest (by the table)", "Chest (by the table, 2)", "Chest (by the table, 3)"), [])
        self.assertEqual(misses("Chest (by the second bed)", "Main hall chest (east)"), [])
        self.assertEqual(len(misses("Wardrobe (second)")), 1)
        self.assertIn("'Wardrobe'", misses("Wardrobe (second)")[0])
        self.assertIn("'Chest (by the table)'", misses("Chest (by the table, 2)")[0])
        self.assertIn("'Chest (by the table, 2)'", misses("Chest (by the table)", "Chest (by the table, 3)")[0])
        self.assertIn("'Chest (second)'", misses("Chest", "Chest (third)")[0])


class Doors(unittest.TestCase):
    """Marked doors (DESIGN 8.7): their shape, without game data."""

    def check(self, doors):
        errors, warnings = [], []
        refs = E.check_doors({"doors": doors}, errors, warnings)
        return refs, errors, warnings

    def test_marks(self):
        refs, errors, warnings = self.check([{"ref": "Skyrim.esm|0x0001A6F5", "label": "Whiterun", "restock": True},
                                             {"ref": "Skyrim.esm|0x0001A6F6", "restock": False}])
        self.assertEqual((errors, warnings), ([], []))
        self.assertEqual([w for w, _k in refs], ["doors[0]", "doors[1]"])

    def test_bad_entries(self):
        refs, errors, warnings = self.check([{"ref": "Skyrim.esm|0x0001A6F5", "restock": "yes"}, "Skyrim.esm|0x0001A6F6",
                                             {"ref": "Skyrim.esm|0x0001A6F5", "restock": True, "lock": 1}, {"ref": "Skyrim.esm|0x0001A6F7"}])
        self.assertEqual(len(refs), 3)
        self.assertTrue(any("'restock' must be true" in e for e in errors))
        self.assertTrue(any("doors[1]: expected an object" in e for e in errors))
        self.assertTrue(any("listed twice" in w for w in warnings))
        self.assertTrue(any("unknown key 'lock'" in w for w in warnings))
        self.assertTrue(any("doors[3]: no 'restock'" in w for w in warnings))

    def test_not_a_list(self):
        refs, errors, _warnings = self.check({"ref": "Skyrim.esm|0x0001A6F5"})
        self.assertEqual(refs, [])
        self.assertEqual(len(errors), 1)


class Keep(unittest.TestCase):
    """The keep block (DESIGN 8.3): one list with amounts, restock targets of their own, older files' quotas."""

    def check(self, keep):
        errors, warnings, refs, keywords = [], [], [], []
        E.check_keep(keep, errors, warnings, ["ammo.arrows", "alchemy.potions"], refs, keywords)
        return errors, warnings, refs, keywords

    def test_new_form(self):
        errors, warnings, refs, keywords = self.check({"always": ["ammo.arrows", {"category": "alchemy.potions", "count": 3}],
                                                       "never": ["alchemy.potions"],
                                                       "restock": [{"keywordsAny": ["VendorItemArrow"], "forms": ["Skyrim.esm|0x0001397D"], "count": 50}]})
        self.assertEqual((errors, warnings), ([], []))
        self.assertEqual([w for w, _k in refs], ["keep.restock[0].forms[0]"])
        self.assertEqual(keywords, [("keep.restock[0].keywordsAny", "VendorItemArrow")])

    def test_older_quotas_still_read(self):
        self.assertEqual(self.check({"quotas": [{"category": "ammo.arrows", "quota": 6, "restock": True}]})[:2], ([], []))

    def test_bad_entries(self):
        errors, warnings, _refs, _kw = self.check({"always": [{"category": "ammo.arrows"}], "never": [{"category": "ammo.arrows", "count": 1}],
                                                   "restock": [{"category": "ammo.bolts", "count": 2, "restock": True}]})
        self.assertTrue(any("keep.always[0]: 'count'" in e for e in errors))
        self.assertTrue(any("keep.never[0]: expected a string" in e for e in errors))
        self.assertTrue(any("unknown category 'ammo.bolts'" in e for e in errors))
        self.assertTrue(any("keep.restock[0]: unknown key 'restock'" in w for w in warnings))


class FakeRec:
    def __init__(self, persistent=False):
        self.flags = E.REC_FLAG_PERSISTENT if persistent else 0


class FakeLoadOrder:
    def __init__(self, cells):
        self.cells = cells  # cell key -> {ref key: (FakeRec, None)}

    def cell_refs(self, cell):
        return self.cells.get(E.kl(cell), {})


class CatchAll(unittest.TestCase):
    """The master only in reach in its cell: each other area needs its own master in reach (DESIGN 6.7)."""

    MAIN, FOYER, CELLAR = ("Home.esp", 0x10), ("Home.esp", 0x20), ("Home.esp", 0x30)
    MASTER, URN, CHEST, PERSISTENT = ("Home.esp", 0x100), ("Home.esp", 0x200), ("Home.esp", 0x300), ("Home.esp", 0x400)

    def setUp(self):
        self.decode = E.decode_ref
        E.decode_ref = lambda _lo, _rec, _types, _refs: {"baseType": "CONT", "deleted": False}

    def tearDown(self):
        E.decode_ref = self.decode

    def run_check(self, area_masters, foyer_refs=None, persistent=()):
        refs = {E.kl(self.MASTER): (FakeRec(), None), E.kl(self.URN): (FakeRec(), None), E.kl(self.CHEST): (FakeRec(), None),
                E.kl(self.PERSISTENT): (FakeRec(True), None)}
        for r in persistent:
            refs[E.kl(r)] = (FakeRec(True), None)
        ref_cell = {E.kl(self.MASTER): self.MAIN, E.kl(self.URN): self.FOYER, E.kl(self.CHEST): self.CELLAR,
                    E.kl(self.PERSISTENT): self.CELLAR}
        lo = FakeLoadOrder({E.kl(self.FOYER): {E.kl(self.URN): refs[E.kl(self.URN)]} if foyer_refs is None else foyer_refs,
                            E.kl(self.CELLAR): {E.kl(self.CHEST): refs[E.kl(self.CHEST)]}})
        names = {E.kl(self.FOYER): "cells[0] (Foyer)", E.kl(self.CELLAR): "cells[1] (Cellar)"}
        warnings, info = [], {}
        E.catch_all_warnings(lo, [self.MAIN, self.FOYER, self.CELLAR], self.MAIN, ref_cell, refs, self.MASTER, area_masters, names,
                             warnings, info)
        return warnings, info

    def test_area_without_master_is_a_warning(self):
        warnings, _info = self.run_check([("cells[1].master", self.CHEST, self.CELLAR)])
        self.assertEqual(len(warnings), 1)
        self.assertTrue(warnings[0].startswith("cells[0] (Foyer): no master in reach there"))
        self.assertIn('Add "master" to this entry', warnings[0])

    def test_every_area_with_its_master(self):
        warnings, _info = self.run_check([("cells[0].master", self.URN, self.FOYER), ("cells[1].master", self.CHEST, self.CELLAR)])
        self.assertEqual(warnings, [])

    def test_a_persistent_area_master_reaches_every_area(self):
        warnings, _info = self.run_check([("cells[1].master", self.PERSISTENT, self.CELLAR)])
        self.assertEqual(warnings, [])

    def test_an_area_without_containers_is_info(self):
        warnings, info = self.run_check([("cells[1].master", self.CHEST, self.CELLAR)], foyer_refs={})
        self.assertEqual(warnings, [])
        self.assertEqual(info["areasWithoutContainers"], ["cells[0] (Foyer)"])


class RemovedRefTests(unittest.TestCase):
    def test_player_parent_and_parked_refs_are_not_upgrades(self):
        import struct
        from types import SimpleNamespace
        def removed(plugin="Skyrim.esm", opposite=1, z=0, disabled=True):
            fields = {"XESP": struct.pack("<II", 0x14, opposite), "DATA": struct.pack("<3f", 0, 0, z)}
            return E._removed_by_mod(SimpleNamespace(get=fields.get, flags=E.REC_FLAG_INITIALLY_DISABLED if disabled else 0,
                                                     plugin=SimpleNamespace(resolve=lambda key: (plugin, key))))
        self.assertTrue(removed("SKYRIM.ESM", disabled=False))
        self.assertFalse(removed("Other.esp"))
        self.assertTrue(removed(opposite=0, z=-30000))
        self.assertFalse(removed(opposite=0, z=-29000))
        self.assertFalse(removed(opposite=0, z=-30000, disabled=False))


class SelfSortingContainers(unittest.TestCase):
    """SelfSorting `containers`: a base container, or a placed reference of one (DESIGN 9.1)."""

    BASE, REF, MISC = ("Shipper.esm", 0x100), ("Shipper.esm", 0x200), ("Shipper.esm", 0x300)

    class Plugin:
        name = "Shipper.esm"

        @staticmethod
        def resolve(fid):
            return ("Shipper.esm", fid)

    class Placed:
        def __init__(self, base):
            self.plugin = SelfSortingContainers.Plugin()
            self.base = base

        def get(self, sig):
            return E.struct.pack("<I", self.base) if sig == "NAME" else None

    def run_check(self, containers, reason="ships its contents away"):
        lo = type("LO", (), {})()
        lo.plugins = [self.Plugin()]
        lo.lookup = lambda key, types: object() if "CONT" in types and E.kl(key) == E.kl(self.BASE) else None
        lo.ref_cells = lambda: {E.kl(self.REF): (("Shipper.esm", 0x10), self.Placed(self.BASE[1])),
                                E.kl(("Shipper.esm", 0x400)): (("Shipper.esm", 0x10), self.Placed(self.MISC[1]))}
        doc = {"homes": [{"plugin": "Shipper.esm", "containers": containers, "reason": reason}]}
        errors, warnings = [], []
        E.check_self_sorting(lo, doc, errors, warnings)
        return errors, warnings

    def test_base_container_and_its_reference(self):
        self.assertEqual(self.run_check(["Shipper.esm|0x00000100", "Shipper.esm|0x00000200"]), ([], []))

    def test_not_a_container(self):
        errors, _warnings = self.run_check(["Shipper.esm|0x00000300", "Shipper.esm|0x00000400"])
        self.assertEqual(len(errors), 2)
        self.assertIn("is not a container or a reference of one", errors[0])

    def test_reason_must_be_text(self):
        errors, _warnings = self.run_check(["Shipper.esm|0x00000100"], reason=3)
        self.assertEqual(errors, ["homes[0] (Shipper.esm): 'reason' must be a string"])


if __name__ == "__main__":
    unittest.main()
