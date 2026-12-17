// ============================================================
//  AERIS weather clock - parametric enclosure
//  Target display: 2.8" ILI9341 module, PCB ~50 x 69.2 mm,
//  active area 43.2 x 57.6 mm, landscape.
//
//  Print:
//    front bezel: face down, no supports.
//    back body:   back wall on the bed (rotate 180° about X),
//                 tree supports for the internal display shelf.
//  Export:
//    openscad -D 'part="front"' -o enclosure_front.stl enclosure.scad
//    openscad -D 'part="back"'  -o enclosure_back.stl  enclosure.scad
// ============================================================

$fn = 64;

part = "both";          // "both" | "front" | "back"

case_w = 92;            // outer width
case_h = 72;            // outer height
case_d = 32;            // total depth
corner = 8;             // outer corner radius
wall = 2.4;             // wall thickness
bezel_t = 4;            // front bezel thickness
body_d = case_d - bezel_t;

win_w = 60;             // window: active area 57.6 x 43.2 + margin
win_h = 46;
disp_w = 69.2;          // display PCB, landscape
disp_h = 50;
disp_t = 1.6;

inner_w = case_w - 2 * wall;
inner_h = case_h - 2 * wall;
shelf_z = 0;            // back body local front face
shelf_t = 2.4;
ledge_open_w = 62;
ledge_open_h = 46;

screw_x = 40;
screw_y = 30;
screw_insert_d = 3.8;
screw_insert_depth = 5.2;
screw_pilot_d = 2.2;

// ------------------------------------------------------------
module rbox(w, h, d, r) {
  // rounded rectangle, centred in X/Y, from z=0 to z=d
  translate([-w / 2 + r, -h / 2 + r, 0])
    hull() {
      cylinder(r = r, h = d);
      translate([w - 2 * r, 0, 0]) cylinder(r = r, h = d);
      translate([0, h - 2 * r, 0]) cylinder(r = r, h = d);
      translate([w - 2 * r, h - 2 * r, 0]) cylinder(r = r, h = d);
    }
}

module screw_positions() {
  for (x = [-screw_x, screw_x])
    for (y = [-screw_y, screw_y])
      translate([x, y, 0]) children();
}

// ------------------------------------------------------------
module front_bezel() {
  difference() {
    rbox(case_w, case_h, bezel_t, corner);

    // Screen window
    translate([0, 0, -1])
      rbox(win_w, win_h, bezel_t + 2, 3);

    // Recess in the back for the display PCB; leaves a 2.2 mm front lip.
    translate([0, 0, bezel_t - 1.8])
      rbox(disp_w + 1.0, disp_h + 1.0, 2.0, 2.0);

    // Screw clearance + countersink
    screw_positions()
      translate([0, 0, -1])
        cylinder(d = 2.8, h = bezel_t + 2);
    screw_positions()
      translate([0, 0, -0.01])
        cylinder(d1 = 5.6, d2 = 3.0, h = 1.6);
  }
}

// ------------------------------------------------------------
module back_body() {
  difference() {
    union() {
      // Outer shell with a solid back wall
      difference() {
        rbox(case_w, case_h, body_d, corner);
        translate([0, 0, -0.1])
          rbox(inner_w, inner_h, body_d - wall + 0.1, corner - wall);
      }

      // Display shelf: the PCB edges rest here, behind the bezel.
      translate([0, 0, shelf_z])
        difference() {
          rbox(inner_w + 0.2, inner_h + 0.2, shelf_t, corner - wall);
          translate([0, 0, -1])
            rbox(ledge_open_w, ledge_open_h, shelf_t + 2, 2.0);
          // wire pass-through at the top edge
          translate([-8, 13, -1])
            cube([16, 17, shelf_t + 2]);
        }

      // Four screw bosses with heat-set insert pockets
      screw_positions()
        cylinder(d = 7.0, h = 12);

      // Board cradle: raised pad + two side rails.
      // The board back sits on the pad at z=23.6; components face forward.
      translate([0, 0, body_d - wall - 2])
        rbox(27, 53, 2.0, 3);
      for (x = [-14.6, 14.6])
        translate([x, 0, body_d - wall - 6])
          rbox(2.2, 56, 6.0, 1.0);

      // SHT31 shelf near the bottom vent, tied to the back wall by a rib
      translate([0, -22, 14])
        rbox(30, 20, 2.0, 2);
      translate([0, -22, 14])
        rbox(4, 20, 11.6, 1);

      // Rubber feet pads (small recesses are cut below)
    }

    // Heat-set insert pocket + screw clearance through shelf/boss
    screw_positions() {
      translate([0, 0, -0.01])
        cylinder(d = screw_insert_d, h = screw_insert_depth);
      translate([0, 0, -1])
        cylinder(d = 2.8, h = 18);
    }

    // USB-C cable opening in the bottom wall
    translate([0, -case_h / 2 + wall / 2, 16])
      cube([14, 8, 10], center = true);

    // Button opening in the top wall (6 mm cap, 8 mm recess)
    translate([0, case_h / 2 - wall / 2, 18])
      rotate([90, 0, 0])
        cylinder(d = 6.2, h = wall + 2, center = true);
    translate([0, case_h / 2 - 0.4, 18])
      rotate([90, 0, 0])
        cylinder(d = 8.4, h = 2.2, center = true);

    // Bottom ventilation slots (leave the center clear for the USB plug)
    for (x = [-30, -18, 18, 30])
      translate([x, -case_h / 2 + wall / 2, 9])
        cube([3, 7, 9], center = true);

    // Side vents behind the board
    for (x = [-33, 33])
      translate([x, 0, body_d - wall / 2])
        cube([3.5, 16, 6], center = true);
  }
}

// ------------------------------------------------------------
if (part == "front") {
  front_bezel();
} else if (part == "back") {
  back_body();
} else {
  // Simple exploded view for inspection
  translate([-58, 0, 0]) front_bezel();
  translate([58, 0, 0]) back_body();
}
