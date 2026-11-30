// Parametric first-fit screen bezel for the 2.4 inch TFT board.
// Units: mm. Render (F6) and export STL in OpenSCAD.
// This is a fit-check bezel only; the main electronics enclosure is still pending
// the ESP32/GPS/battery dimensions and connector locations.

$fn = 64;

// Measured screen PCB
pcb_w = 42.72;
pcb_h = 70.30;
pcb_t = 1.20;
hole_d = 2.10;
hole_edge_x = 2.50;
hole_edge_y = 2.50;
va_x = 2.65;
va_y = 7.29;
va_w = 37.42;
va_h = 49.66;

// Print-fit parameters; adjust after a small test print if needed.
window_clearance = 0.30; // total added to VA width and height
fastener_clearance = 0.35; // M2 screw clearance through printed bezel
bezel_margin = 5.0; // border outside the PCB outline
bezel_t = 2.4;
corner_r = 3.0;

bezel_w = pcb_w + 2*bezel_margin;
bezel_h = pcb_h + 2*bezel_margin;
window_w = va_w + window_clearance;
window_h = va_h + window_clearance;
window_x = bezel_margin + va_x - window_clearance/2;
window_y = bezel_margin + va_y - window_clearance/2;

module rounded_plate(w, h, t, r) {
    linear_extrude(height=t)
        offset(r=r)
            square([w-2*r, h-2*r]);
}

difference() {
    rounded_plate(bezel_w, bezel_h, bezel_t, corner_r);

    // LCD visible-area opening, registered to the PCB origin.
    translate([window_x, window_y, -0.1])
        cube([window_w, window_h, bezel_t+0.2]);

    // Four mounting holes aligned with the measured PCB holes.
    for (x = [hole_edge_x, pcb_w-hole_edge_x])
        for (y = [hole_edge_y, pcb_h-hole_edge_y])
            translate([bezel_margin+x, bezel_margin+y, -0.1])
                cylinder(d=hole_d+fastener_clearance, h=bezel_t+0.2);
}

// Assembly reference (not printed): uncomment to preview PCB alignment.
// translate([bezel_margin, bezel_margin, bezel_t])
//     %cube([pcb_w, pcb_h, pcb_t]);
