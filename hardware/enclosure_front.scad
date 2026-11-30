// Concept front panel for the GPSDash handheld enclosure.
// Units: mm. Print this flat as an early fit/layout check.
// Screen dimensions are measured; GPS, battery and controls remain adjustable
// placeholders until their exact dimensions are supplied.

$fn = 64;

// Screen PCB and visible-area measurements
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

// Print-fit settings
window_clearance = 0.30;       // total added to VA width and height
fastener_clearance = 0.35;     // through-hole clearance for nominal M2 screws
panel_t = 2.4;
corner_r = 4.0;
outer_w = 56.0;
side_margin = (outer_w-pcb_w)/2;
top_margin = 5.0;
gps_zone_h = 8.0;              // placeholder; module footprint needed
display_gap = 5.0;
controls_h = 9.0;
bottom_margin = 5.0;

// Front controls: two buttons flanking a centered USB-C opening.
button_d = 5.0;                // placeholder for button cap/shaft
button_spacing = 27.0;         // button center-to-center
usb_w = 9.5;                   // placeholder; tune to actual connector
usb_h = 4.5;
usb_corner_r = 1.0;

pcb_y = top_margin + gps_zone_h;
controls_y = pcb_y + pcb_h + display_gap + controls_h/2;
outer_h = top_margin + gps_zone_h + pcb_h + display_gap + controls_h + bottom_margin;
window_w = va_w + window_clearance;
window_h = va_h + window_clearance;
window_x = side_margin + va_x - window_clearance/2;
window_y = pcb_y + va_y - window_clearance/2;

module rounded_plate(w, h, t, r) {
    linear_extrude(height=t)
        offset(r=r)
            square([w-2*r, h-2*r]);
}

module rounded_cutout(w, h, t, r) {
    linear_extrude(height=t)
        offset(r=r)
            square([w-2*r, h-2*r]);
}

difference() {
    rounded_plate(outer_w, outer_h, panel_t, corner_r);

    // LCD window, aligned to the PCB's measured VA origin.
    translate([window_x, window_y, -0.1])
        cube([window_w, window_h, panel_t+0.2]);

    // Screen PCB fastener holes.
    for (x = [hole_edge_x, pcb_w-hole_edge_x])
        for (y = [hole_edge_y, pcb_h-hole_edge_y])
            translate([side_margin+x, pcb_y+y, -0.1])
                cylinder(d=hole_d+fastener_clearance, h=panel_t+0.2);

    // Paired button holes with a centered USB-C access opening.
    for (x = [outer_w/2-button_spacing/2, outer_w/2+button_spacing/2])
        translate([x, controls_y, -0.1])
            cylinder(d=button_d, h=panel_t+0.2);

    translate([outer_w/2-usb_w/2, controls_y-usb_h/2, -0.1])
        rounded_cutout(usb_w, usb_h, panel_t+0.2, usb_corner_r);
}

// GPS antenna/module is planned at the top of the enclosure. Keep this area
// free of metal; the actual mounting geometry depends on its final footprint.
// Battery is planned in the rear cavity below/behind the display; its thickness
// will set the enclosure depth.

// Optional transparent PCB alignment reference (not printed):
// translate([side_margin, pcb_y, panel_t]) %cube([pcb_w, pcb_h, pcb_t]);
