/* Screenshots and their callouts. Boxes are in the screenshot's own pixels: 1600 x 900 window captures
   (--window 1600x900, see ../README.md for the commands) unless the figure has a size of its own;
   crop = [x, y, width, height]; width = display px (default: the column).
   Callouts are numbered in order (or by n); the legend under each figure uses the same numbers.
   c places the badge: tl/tr/bl/br on a corner of the box, r/l beside it (toolbar rows); at: [x, y] puts it
   there with a leader line. */
window.FIGS = {
  hero: {
    src: "hero.jpg", size: [1600, 760], crop: [0, 0, 1600, 700],
    caption: "Breezehome as the editor draws it, from your own meshes and textures.",
    callouts: []
  },
  start: {
    src: "start.png", width: 600,
    caption: "The window before a home is open: the homes rail, the start panel with the homes in progress, and the inspector.",
    callouts: [
      { box: [4, 4, 1596, 38], c: "tl" },
      { box: [6, 50, 312, 864], c: "tr" },
      { box: [404, 112, 1214, 500], c: "tr" },
      { box: [1228, 50, 1596, 864], c: "tr" },
      { box: [4, 876, 1596, 897], c: "tl" }
    ]
  },
  mods: {
    src: "homes-by-mod.png", size: [1600, 300], crop: [0, 44, 320, 216], width: 280,
    caption: "The homes rail, searched by Nexus id, with Whitepeak Tower open: the mod, its home and the last scan.",
    callouts: [
      { box: [16, 56, 260, 87], c: "tl" },
      { box: [272, 63, 294, 83], c: "tr" },
      { box: [18, 98, 294, 115], c: "tl" },
      { box: [16, 124, 298, 152], c: "bl" },
      { box: [32, 163, 82, 178], c: "r" },
      { box: [16, 234, 178, 252], c: "r" }
    ]
  },
  view3d: {
    src: "view3d-overview.jpg", crop: [320, 0, 1280, 834],
    caption: "A home open in the 3D view (Whitepeak Tower), with the viewport's toolbar: Layers, Colours, Camera, Pick anything.",
    callouts: [
      { box: [512, 100, 968, 778], c: "tr" },
      { box: [1234, 100, 1590, 160], c: "tr" },
      { box: [328, 803, 900, 826], c: "r" },
      { box: [337, 58, 413, 83], c: "bl" },
      { box: [427, 58, 605, 83], c: "bl" },
      { box: [624, 58, 698, 83], c: "bl" },
      { box: [757, 7, 841, 37], c: "r" }
    ]
  },
  plan: {
    src: "floor-plan.png", crop: [320, 44, 1280, 790],
    caption: "The floor plan: the same home seen from above, north up. The selected satchel is marked on the plan and open in the Selection panel.",
    callouts: [
      { box: [337, 58, 413, 83], c: "bl" },
      { box: [427, 58, 605, 83], c: "bl" },
      { box: [937, 285, 961, 309], c: "tr" },
      { box: [330, 770, 462, 792], c: "tr" },
      { box: [1196, 53, 1210, 67], c: "bl" }
    ]
  },
  select3d: {
    src: "view3d-select.jpg", crop: [540, 98, 1060, 330],
    caption: "Selected in 3D: the potion basket gets a yellow frame and the Selection panel opens on the right, its picture next to its name and kind.",
    callouts: []
  },
  rolePane: {
    src: "view3d-select.jpg", crop: [1228, 216, 364, 556], width: 205,
    caption: "A container's role in the Selection panel.",
    callouts: [
      { box: [1236, 244, 1584, 484], c: "tr" },
      { box: [1236, 506, 1584, 584], c: "tr" },
      { box: [1236, 598, 1584, 648], c: "tr" },
      { box: [1236, 662, 1584, 732], c: "tr" },
      { box: [1238, 750, 1334, 766], c: "r" }
    ]
  },
  ignored: {
    src: "role-ignored.jpg", crop: [1228, 96, 364, 544], width: 188,
    caption: "A respawning chest (Legacy of the Dragonborn): the draft already made it off-limits, with the reason as its note.",
    callouts: [
      { box: [1340, 126, 1398, 140], c: "r" },
      { box: [1236, 395, 1420, 434], c: "r" },
      { box: [1236, 580, 1584, 632], c: "tr" }
    ]
  },
  containers: {
    src: "containers-table.png", crop: [320, 580, 900, 150],
    caption: "The drawer's Containers tab lists every container with its role; click a row to select it.",
    callouts: [
      { box: [638, 624, 814, 728], c: "tr" },
      { box: [818, 624, 914, 728], c: "tr" }
    ]
  },
  multi3d: {
    src: "multi-select.jpg", crop: [372, 160, 566, 632], width: 180,
    caption: "Three sacks selected at once.",
    callouts: [ { box: [382, 172, 930, 786], c: "tl" } ]
  },
  multiPane: {
    src: "multi-select.jpg", crop: [1228, 96, 364, 440], width: 180,
    caption: "The Selection panel edits them together.",
    callouts: [
      { n: 2, box: [1236, 102, 1418, 142], c: "br" },
      { n: 3, box: [1236, 184, 1266, 198], c: "r" },
      { n: 4, box: [1236, 212, 1584, 300], c: "tr" },
      { n: 5, box: [1236, 340, 1404, 374], c: "r" },
      { n: 6, box: [1236, 410, 1584, 494], c: "tr" },
      { n: 7, box: [1236, 511, 1336, 526], c: "r" }
    ]
  },
  mannequin: {
    src: "mannequin.jpg", crop: [320, 104, 1280, 444],
    caption: "A mannequin selected in Whitepeak Tower. The blue see-through boxes are weapon-rack triggers.",
    callouts: [
      { box: [592, 130, 974, 672], c: "tr" },
      { box: [322, 222, 568, 598], c: "tl" },
      { box: [1340, 102, 1408, 118], c: "r" },
      { box: [1236, 244, 1584, 334], c: "tr" },
      { box: [1236, 355, 1584, 406], c: "tr" },
      { box: [1236, 420, 1584, 492], c: "tr" }
    ]
  },
  rackKind: {
    src: "rack.jpg", crop: [1228, 96, 364, 54], width: 294,
    caption: "A shield rack: its kind decides what fits.",
    callouts: [ { box: [1238, 125, 1330, 141], c: "r" } ]
  },
  rack: {
    src: "rack.jpg", crop: [1228, 180, 364, 206], width: 294,
    caption: null,
    callouts: [
      { n: 2, box: [1236, 188, 1470, 228], c: "tr" },
      { n: 3, box: [1236, 299, 1308, 342], c: "r" },
      { n: 4, box: [1236, 347, 1584, 378], c: "tr" }
    ]
  },
  draftsPane: {
    src: "drafts.png", crop: [1228, 94, 364, 480], width: 294,
    caption: "The Draft panel for Aldamar: its master and each container's suggestions.",
    callouts: [
      { box: [1236, 100, 1546, 134], c: "bl" },
      { box: [1236, 172, 1570, 228], c: "tr" },
      { box: [1236, 350, 1400, 508], c: "tr" },
      { box: [1344, 240, 1506, 254], c: "r" }
    ]
  },
  draftsList: {
    src: "drafts.png", crop: [0, 44, 320, 260], width: 240,
    caption: "The homes rail after Draft all homes: draft beside each home and the banner that saves them.",
    callouts: [
      { box: [16, 104, 298, 136], c: "bl" },
      { box: [16, 56, 298, 96], c: "br" },
      { box: [16, 156, 292, 240], c: "bl" }
    ]
  },
  draftsCells: {
    src: "drafts-multicell.png", crop: [1228, 94, 364, 252], width: 245,
    caption: "Lakeview Manor's Draft panel: one home over three cells, compared with its shipped template.",
    callouts: [
      { box: [1236, 100, 1560, 188], c: "br" },
      { box: [1344, 326, 1512, 340], c: "r" }
    ]
  },
  preview: {
    src: "preview.png", crop: [320, 500, 900, 372],
    caption: "Where items go for Aldamar's draft, with the typical haul, under the home.",
    callouts: [
      { box: [677, 582, 874, 613], c: "tl" },
      { box: [883, 582, 960, 613], c: "tl" },
      { box: [334, 622, 770, 640], c: "tl" },
      { box: [334, 676, 900, 696], c: "tr" },
      { box: [538, 648, 742, 868], c: "bl" },
      { box: [775, 622, 936, 640], c: "r" }
    ]
  },
  fill3d: {
    src: "preview-3d-fill.jpg", crop: [320, 52, 1280, 560],
    caption: "Colours by fill in 3D. The master, a barrel, is selected; the green box beside it gets a few items.",
    callouts: [
      { box: [428, 180, 676, 300], c: "br" },
      { box: [340, 466, 640, 608], c: "tl" },
      { box: [684, 142, 1032, 606], c: "tr" },
      { box: [1236, 496, 1584, 544], c: "tr" }
    ]
  },
  planFill: {
    src: "plan-fill.png", crop: [420, 46, 580, 424], width: 330,
    caption: "The same colours on the floor plan.",
    callouts: [
      { box: [428, 180, 676, 300], c: "br" },
      { box: [914, 272, 940, 306], c: "tr" }
    ]
  },
  catLegend: {
    src: "colours-category.jpg", crop: [422, 204, 336, 324], width: 165,
    caption: "Colours by category: each container takes its first category's colour, one hue per group.",
    callouts: []
  },
  doors: {
    src: "doors.png", crop: [320, 575, 900, 170],
    caption: "The drawer's Doors tab for Lakeview Manor: the cellar and the two exterior cells around it.",
    callouts: [
      { box: [748, 682, 1086, 706], c: "l" },
      { box: [1094, 624, 1160, 736], c: "tl" },
      { box: [334, 652, 560, 736], c: "tr" }
    ]
  },
  template: {
    src: "template.png", size: [1600, 1200], crop: [1228, 98, 364, 512], width: 170,
    caption: "The Template panel: details and summary.",
    callouts: [
      { box: [1236, 128, 1584, 445], c: "tr" },
      { box: [1236, 456, 1584, 604], c: "tr" }
    ]
  },
  templateSave: {
    src: "template.png", size: [1600, 1200], crop: [1228, 612, 364, 506], width: 170,
    caption: "Areas, keep rules, and where Save writes.",
    callouts: [
      { n: 3, box: [1236, 618, 1584, 870], c: "tr" },
      { n: 4, box: [1236, 955, 1584, 1038], c: "tr" },
      { n: 5, box: [1236, 1076, 1400, 1114], c: "tr" }
    ]
  }
};
