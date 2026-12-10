"""Self-tests of the data checker's rules that need no game files (`esm_dump.py check`; tools/README.md).

Run: python -I tools/tests/test_esm_dump_check.py (ctest --preset core-tests runs it too, as esm_dump_check).
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import esm_dump as E  # noqa: E402


def template(cell, cells=(), replaces=()):
    return {"$schema": "dovastash-layout-1", "name": "Home", "cell": cell, "cells": list(cells), "replaces": list(replaces)}


def conflicts(files):
    docs = [(Path(f), doc, None) for f, doc in files]
    results = [{"errors": [], "warnings": []} for _ in files]
    E.shipped_template_conflicts(docs, results)
    return [r["errors"] for r in results]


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



class PromptIcons(unittest.TestCase):
    def check(self, doc, cats=("books", "books.notes")):
        errors, warnings = [], []
        info = E.check_prompt_icons({"$schema": "dovastash-prompticons-1", **doc}, errors, warnings, list(cats))
        return errors, warnings, info

    def test_clean(self):
        self.assertEqual(self.check({"font": "$Iconographia", "icons": {"books": "P", "books.notes": "w", "_note": "x"}}),
                         ([], [], {"icons": 2}))

    def test_bad_entries_warn(self):
        errors, warnings, _ = self.check({"font": "$Iconographia", "icons": {"books": "PP", "bad id": "x", "scrolls": "n", "user.mine": "w"}})
        self.assertEqual(errors, [])
        self.assertEqual(len(warnings), 3)  # two characters, not an id, unknown category (a filter id is fine)

    def test_no_font_or_icons(self):
        self.assertEqual(len(self.check({"icons": {}})[0]), 1)
        self.assertEqual(len(self.check({"font": "F", "icons": []})[0]), 1)

if __name__ == "__main__":
    unittest.main()
