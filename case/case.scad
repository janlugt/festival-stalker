// Festival stalker case: coloured shell + translucent LED diffuser ring
// + coloured centre cap, for the 68 mm round single board (pcb/).
//
// Coordinates follow pcb/design.py: x right, y up (12 o'clock), z up from
// the bottom of the case. Angles (theta) are clockwise from 12 o'clock,
// seen from the top, like the LED and edge-part angles in the PCB design.
//
// Stack (z, mm):
//   0.0 .. 1.6   floor (LoRa flex antenna lies in a recess in it)
//   1.6 .. 10.6  battery cavity (LiPo up to 8 mm thick), bat_t + 1 mm
//  10.6 .. 12.2  PCB, resting on ribs, clamped by the lid's lip
//  15.7          shell rim = underside of the lid (2.7 mm air above LEDs)
//  18.9          top of the lid
// The heights follow bat_t: a thicker battery raises the board and the lid.
//
// The lid is held by a 3-lug bayonet: place it with the lid mark 20 deg
// anticlockwise of the lanyard ear, press down, twist clockwise until it
// clicks. The lugs are unevenly spaced (0/90/270 deg), so the lid only
// fits one way.
//
// Use the Customizer (Window > Customizer) to pick the part and tweak the
// battery size or fit clearances. `part` values:
//   assembly   everything in place (preview colours, board as a ghost)
//   exploded   lid lifted, with board, battery and antenna shown
//   shell      the coloured body, in print orientation
//   ring       the translucent diffuser ring (print upside down: lid_print)
//   cap        the coloured centre cap
//   lid_print  ring + cap flipped for printing (multi-material on one plate)
//   ring_print / cap_print   the two halves of lid_print, for 3MF export
//   shell_view shell with the battery and antenna in place
//   board / battery / antenna   reference volumes used by fit_check.py

/* [Part] */
part = "assembly"; // [assembly, exploded, shell, shell_view, ring, cap, lid_print, ring_print, cap_print, board, battery, antenna]

/* [Colours (preview only)] */
body_color = "#e4572e";
ring_color = "#f4f4f4";
// Ring opacity in previews
ring_alpha = 0.55;

/* [Battery] */
// Battery width (across), incl. tolerance
bat_w = 35;
// Battery length incl. protection PCB (wires leave toward 225 deg)
bat_l = 52;
// Battery thickness; the cavity is 1 mm deeper (foam tape, swelling)
bat_t = 8;
// Shift of the battery toward 135 deg, making room for the antenna
bat_shift = 3;

/* [Fit] */
// General sliding clearance
clear = 0.2;
// Gap between the lid lip and the top of the PCB (0 = clamp hard)
lip_gap = 0.05;
// Cap-to-ring gap: 0 for one multi-material print, 0.1 for separately printed parts glued together
cap_gap = 0;
// Click detents at the end of the bayonet twist
detents_on = true;

/* [Hidden] */
$fn = 160;

// --- board (pcb/design.py) ---
board_r = 34.0;
board_t = 1.6;
led_r = 31.6;
// LED_THETA in pcb/design.py
led_theta = [
    8.44, 19.84, 31.25, 42.66, 54.06, 65.47, 76.88, 88.28, 99.69, 111.09,
    122.5, 147.5, 157, 166.5, 193.5, 203.62, 213.75, 236.25, 246.7, 257.15,
    267.6, 278.05, 288.5, 300, 311.41, 322.81, 334.22, 345.62, 357.03];

// --- shell ---
wall = 1.8;
r_in = 34.8;
r_out = r_in + wall;
floor_t = 1.6;
board_z0 = floor_t + bat_t + 1.0;
board_z1 = board_z0 + board_t;
lid_z0 = board_z1 + 3.5;
lid_z1 = lid_z0 + 3.2;
chamfer = 0.8;

// --- lid: clamping lip + bayonet ---
lip_r0 = 33.4;
lip_r1 = r_in - clear;
twist = 20;
lugs = [0, 90, 270];
lug_w = 8;            // degrees
lug_z0 = board_z1 + 0.3;
lug_z1 = board_z1 + 1.5;
lug_r1 = 35.5;
groove_r1 = lug_r1 + clear;
groove_z0 = lug_z0 - 0.1;
groove_z1 = lug_z1 + 0.2;

// ring / cap split: a cone, so both halves print without supports
ring_r_top = 27.0;
ring_r_bot = 25.4;

// --- board supports ---
ribs = [0, 45, 90, 155, 205, 270];
rib_w = 5;
rib_r0 = 32.6;

// --- edge parts on the PCB ---
usb_th = 180;  usb_w = 8.94;  usb_h = 3.26;  usb_front = 34.55;
usb_zc = board_z1 + usb_h / 2;
sw_th = 135;   sw_zc = board_z1 + 0.75;
jst_th = 225;
cable_th = 292.5;
ipex = [-10.8, 9.6];
patch_c = [0, 10];  patch_s = 18;  patch_h = 4;
e22 = [-25.64, -9.55, -9.36, 11.55];  // x0 y0 x1 y1
e22_h = 3.0;

// --- lanyard ear (12 o'clock) ---
ear_r = 5.5;
ear_d = 40.5;
ear_hole = 2.0;
ear_h = 6;

// --- LoRa flex antenna (Molex 211140-0100, 38 x 10 mm) ---
ant_l = 38.6;
ant_w = 10.6;
ant_x = -21.5;   // in the battery frame (see battery_frame)

// ======================================================================
// helpers

module at(t) rotate([0, 0, -t]) children();

function polar(t, r) = [r * sin(t), r * cos(t)];

// annular sector between clockwise angles a0..a1
module sector(r0, r1, z0, z1, a0, a1) {
    n = max(2, ceil(abs(a1 - a0) / 1.5));
    pts = concat(
        [for (i = [0:n]) polar(a0 + (a1 - a0) * i / n, r1)],
        [for (i = [n:-1:0]) polar(a0 + (a1 - a0) * i / n, r0)]);
    translate([0, 0, z0]) linear_extrude(z1 - z0) polygon(pts);
}

// box centred on the radial line at theta: tangential width w, radial r0..r1
module rbox(t, w, r0, r1, z0, z1)
    at(t) translate([-w / 2, r0, z0]) cube([w, r1 - r0, z1 - z0]);

// rounded-rectangle hole through the wall at theta (w x h, centred at zc)
module rslot(t, w, h, zc, r0, r1, rr)
    at(t) translate([0, r0, zc]) rotate([-90, 0, 0])
        linear_extrude(r1 - r0)
            offset(rr) square([w - 2 * rr, h - 2 * rr], center = true);

// battery frame: +y along the battery's long axis toward 45 deg,
// +x toward 135 deg (the switch side)
module battery_frame() at(45) children();

// hull-sweep a convex keep-out through the bayonet twist, in lid coordinates
module swept(steps = 10)
    for (i = [0:steps - 1]) hull() {
        rotate([0, 0, -twist + twist * i / steps]) children();
        rotate([0, 0, -twist + twist * (i + 1) / steps]) children();
    }

// ======================================================================
// shell

module ear()
    hull() {
        translate([0, ear_d, 0]) cylinder(r = ear_r, h = ear_h);
        translate([-ear_r, r_in - 1, 0]) cube([2 * ear_r, 1, ear_h]);
    }

module shell_outer() {
    cylinder(r1 = r_out - chamfer, r2 = r_out, h = chamfer);
    translate([0, 0, chamfer - 0.01]) cylinder(r = r_out, h = lid_z0 - chamfer + 0.01);
    ear();
}

module ribs()
    for (t = ribs) {
        // support under the PCB edge
        rbox(t, rib_w, rib_r0, r_in + 0.5, floor_t - 0.1, board_z0);
        // shoulder that centres the PCB (stays below the lid lip)
        rbox(t, rib_w, board_r + 0.1, r_in + 0.5, board_z0 - 0.1, board_z1 - 0.2);
    }

// two fins either side of the USB-C receptacle nose: stop the round PCB
// from rotating in the case
fin_x0 = usb_w / 2 + 0.15;
fin_x1 = fin_x0 + 2.4;
module usb_fins()
    at(usb_th) for (s = [-1, 1]) mirror([s < 0 ? 1 : 0, 0, 0])
        translate([fin_x0, 34.2, board_z0]) cube([fin_x1 - fin_x0, r_in + 0.5 - 34.2, lid_z0 - board_z0]);

module battery_guides()
    battery_frame() translate([bat_shift, 0, 0]) {
        gx = bat_w / 2 + 0.3;
        gl = bat_l * 0.6;
        for (s = [-1, 1]) translate([s > 0 ? gx : -gx - 1, -gl / 2, floor_t - 0.1])
            cube([1, gl, 1.6]);
        // closed end at 45 deg; the wire end (225 deg) stays open
        translate([-7.5, bat_l / 2 + 0.3, floor_t - 0.1]) cube([15, 1, 1.6]);
    }

module usb_recess()
    rslot(usb_th, 12.4, 6.6, usb_zc, 35.5, r_out + 1, 2.0);

module usb_cut() {
    rslot(usb_th, 9.4, 3.4, usb_zc, 33, r_out + 1, 1.2);   // plug shell
    usb_recess();                                           // plug overmould
    // flat pocket for the receptacle nose (its corners pass r_in)
    at(usb_th) translate([-fin_x0, 33, board_z0 - 0.3])
        cube([2 * fin_x0, 34.9 - 33, lid_z0 - board_z0 + 1]);
}

module switch_cut() {
    rslot(sw_th, 4.6, 2.2, sw_zc, 33, r_out + 1, 0.5);     // lever travel
    rslot(sw_th, 10, 5, sw_zc, 35.4, r_out + 1, 2.0);       // fingernail scoop
}

module channels() {
    // battery wires: up past the PCB edge to the JST plug
    rbox(jst_th, 5.0, r_in - 0.5, 35.8, floor_t, lid_z0 + 1);
    // antenna coax: from the floor antenna up to the E22's IPEX
    rbox(cable_th, 2.6, r_in - 0.5, 35.6, floor_t, lid_z0 + 1);
}

module bayonet_grooves()
    for (t = lugs) {
        sector(r_in - 0.5, groove_r1, groove_z0, groove_z1,
               t - twist - lug_w / 2 - 1, t + lug_w / 2 + 1);
        sector(r_in - 0.5, groove_r1, groove_z0, lid_z0 + 1,
               t - twist - lug_w / 2 - 1, t - twist + lug_w / 2 + 1);
    }

// click bumps the lugs ride over in the last degree of the twist
module detents()
    for (t = lugs) at(t - lug_w / 2 - 1.0)
        translate([0, groove_r1, groove_z0]) cylinder(r = 0.45, h = groove_z1 - groove_z0, $fn = 24);

module antenna_recess()
    battery_frame() translate([ant_x - ant_w / 2, -ant_l / 2, floor_t - 0.6])
        cube([ant_w, ant_l, 1]);

module shell() {
    difference() {
        union() {
            difference() {
                shell_outer();
                translate([0, 0, floor_t]) cylinder(r = r_in, h = 50);
            }
            ribs();
            usb_fins();
            battery_guides();
        }
        translate([0, ear_d, -1]) cylinder(r = ear_hole, h = ear_h + 2, $fn = 48);
        usb_cut();
        switch_cut();
        channels();
        bayonet_grooves();
        antenna_recess();
    }
    if (detents_on) intersection() {
        detents();
        cylinder(r = r_out - 0.1, h = lid_z0);
    }
}

// ======================================================================
// lid

// keep-outs for everything that sticks up into the lid, each convex,
// with clearance; swept through the twist so the lid can be turned on
module usb_keep()   at(usb_th) translate([-5.4, 24.8, board_z1 - 1]) cube([10.8, 35.2 - 24.8, usb_h + 1.35]);
module fin_keep(s)  at(usb_th) mirror([s < 0 ? 1 : 0, 0, 0])
                        translate([fin_x0 - clear, 34.2 - clear, board_z0]) cube([fin_x1 - fin_x0 + 2 * clear, 1.2, lid_z0 - board_z0]);
module sw_keep()    rbox(sw_th, 9.6, 29.2, 35.0, board_z1 - 1, board_z1 + 1.9);
module jst_keep()   rbox(jst_th, 10.8, 18.5, 35.4, board_z1 - 1, board_z1 + 5.5);
module patch_keep() translate([patch_c.x, patch_c.y, board_z1 - 1 + (patch_h + 1.4) / 2])
                        cube([patch_s + 1, patch_s + 1, patch_h + 1.4], center = true);
module ipex_keep()  translate([ipex.x, ipex.y, board_z1 - 1]) cylinder(r = 3.5, h = 6.6, $fn = 48);
cable_p2 = [-24.5, 12.4];
cable_p3 = polar(cable_th, 35.0);
module cable_keep1() hull() {
    translate([ipex.x, ipex.y, board_z1 - 1]) cylinder(r = 1.4, h = 6.3, $fn = 24);
    translate([cable_p2.x, cable_p2.y, board_z1 - 1]) cylinder(r = 1.4, h = 6.3, $fn = 24);
}
module cable_keep2() hull() {
    translate([cable_p2.x, cable_p2.y, board_z1 - 1]) cylinder(r = 1.4, h = 6.3, $fn = 24);
    translate([cable_p3.x, cable_p3.y, board_z1 - 1]) cylinder(r = 1.4, h = 3.8, $fn = 24);
}

module keepouts() {
    swept() usb_keep();
    swept() fin_keep(1);
    swept() fin_keep(-1);
    swept() sw_keep();
    swept() jst_keep();
    swept() patch_keep();
    swept() ipex_keep();
    swept() cable_keep1();
    swept() cable_keep2();
}

module lid_blank() {
    translate([0, 0, lid_z0]) cylinder(r = r_out, h = lid_z1 - lid_z0 - chamfer + 0.01);
    translate([0, 0, lid_z1 - chamfer]) cylinder(r1 = r_out, r2 = r_out - chamfer, h = chamfer);
    difference() {
        translate([0, 0, board_z1 + lip_gap]) cylinder(r = lip_r1, h = lid_z0 - board_z1 - lip_gap + 0.01);
        translate([0, 0, board_z1]) cylinder(r = lip_r0, h = 10);
    }
    for (t = lugs) sector(lip_r1 - 0.3, lug_r1, lug_z0, lug_z1, t - lug_w / 2, t + lug_w / 2);
}

module lid() difference() { lid_blank(); keepouts(); usb_recess(); }

module cone(g) translate([0, 0, lid_z0 - 0.01])
    cylinder(r1 = ring_r_bot - g, r2 = ring_r_top - g, h = lid_z1 - lid_z0 + 0.02);

module ring() difference() { lid(); cone(0); }
module cap() intersection() { lid(); cone(cap_gap); }

module flip() translate([0, 0, lid_z1]) rotate([180, 0, 0]) children();

// ======================================================================
// reference volumes (real sizes, no clearance) for previews and fit_check

module board() {
    translate([0, 0, board_z0]) cylinder(r = board_r, h = board_t);
    at(usb_th) translate([-usb_w / 2, usb_front - 7.35, board_z1]) cube([usb_w, 7.35, usb_h]);
    rbox(sw_th, 6.7, 29.8, 33.0, board_z1, board_z1 + 1.4);          // switch body
    rbox(sw_th, 1.2, 33.0, 34.5, board_z1 + 0.2, board_z1 + 1.3);    // lever
    rbox(jst_th, 8.0, 19.5, 27.5, board_z1, board_z1 + 4.6);          // JST receptacle
    rbox(jst_th, 6.0, 27.5, 34.3, board_z1 + 0.3, board_z1 + 4.6);    // plug
    translate([patch_c.x - patch_s / 2, patch_c.y - patch_s / 2, board_z1]) cube([patch_s, patch_s, patch_h]);
    translate([e22[0], e22[1], board_z1]) cube([e22[2] - e22[0], e22[3] - e22[1], e22_h]);
    translate([ipex.x, ipex.y, board_z1]) cylinder(r = 1.6, h = e22_h + 2.4, $fn = 24);
    for (t = led_theta) at(t) translate([-1, led_r - 1, board_z1]) cube([2, 2, 0.84]);
}

module battery()
    battery_frame() translate([bat_shift - bat_w / 2, -bat_l / 2, floor_t + 0.2]) cube([bat_w, bat_l, bat_t]);

module antenna()
    battery_frame() translate([ant_x - 5, -19, floor_t - 0.5]) cube([10, 38, 0.4]);

// ======================================================================

if (part == "assembly") {
    color(body_color) shell();
    color(ring_color, ring_alpha) ring();
    color(body_color) cap();
    %board();
} else if (part == "exploded") {
    color(body_color) shell();
    color("#2b7a3d") board();
    color("#9aa4ad") battery();
    color("#c9a227") antenna();
    translate([0, 0, 22]) {
        color(ring_color, ring_alpha) ring();
        color(body_color) cap();
    }
} else if (part == "shell") shell();
else if (part == "shell_view") { color(body_color) shell(); color("#9aa4ad") battery(); color("#c9a227") antenna(); }
else if (part == "ring") ring();
else if (part == "cap") cap();
else if (part == "lid_print") { color(ring_color) flip() ring(); color(body_color) flip() cap(); }
else if (part == "ring_print") flip() ring();
else if (part == "cap_print") flip() cap();
else if (part == "board") board();
else if (part == "battery") battery();
else if (part == "antenna") antenna();
