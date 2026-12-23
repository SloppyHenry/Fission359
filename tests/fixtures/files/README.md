<!-- SPDX-FileCopyrightText: Fission359 contributors -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Old `.fission` files

One folder per format version (`v1/`). The files are written once and **never changed**: every
later program version must still open them (`tests/unit/io/test_fission_file.cpp`). If one of those
tests fails after a format change, write a migration; do not touch the files.

`v1/sketch.fission` is the one file of `v1/` that was not written by a program of format 1: the
step type `sketch` came with format 3 (AP-2.1a). It was written with the hidden test "write the
version 1 fixture files" and then brought into the shape of format 1 (`formatVersion` 1, no
`sketch` field on the step, no `slider` on measures, checksum new). `v3/sketch.fission` is a real
format 3 file with one element of every kind. `v4/extrude.fission` is the first file with a step
`extrude` (AP-2.3b): a 60 × 40 rectangle pulled 25 mm.

`v1/hole.fission` was written by a program of format 4 (the step type `hole` came with AP-2.7b2)
and is kept as it was written; the test expects format 4 for it.

`v5/pattern.fission` (a 10 mm cube in a row of 4, 20 mm apart, the third left out) and
`v5/revolve.fission` (a rectangle turned a full circle) are the first files with a step `pattern`
(AP-2.8b) and `revolve` (AP-2.3c).

`v5/mirror.fission` is the first file with a step `mirror` (AP-2.8c): a 10 mm cube mirrored at x = 30
with the original kept.

`v5/sweep.fission` is the first file with a step `sweep` (AP-2.3, "Entlang Pfad"): a 10 × 4 mm
rectangle swept along a path of two lines (30 and 20 mm) drawn in a second sketch.

`v5/loft.fission` is the first file with a step `loft` (AP-2.3, "Übergang"): two circles (radius
10 and 4, 20 mm apart) blended with straight faces.

`v5/helper_plane_use.fission` is the first file with a step that lies on a helper plane (AP-2.12c):
a helper plane 12 mm above the ground, a 20 × 10 mm rectangle sketched on it (the sketch holds the
reference `F1/helperPlane/plane` in the slot `datum`, no coordinates) and pulled 15 mm up.

`v8/free_body.fission` is the first file with a free-form body (AP-4.1, step `importMesh`, the mesh in
`assets/`): a cube of 20 mm round the origin and an exact cylinder of radius 3 upright through it.
The window tests `app_free_body*` work on copies of it.

`v10/variants.fission` is the first file with variants (AP-5.7b): a box `Breite` × `Halb` × 10 mm
in the variants "Klein" (30 × 15) and "Groß" (80 × 20, the active one).

`v11/filaments.fission` is the first file whose palette entries have a name and a material (AP-5.5):
"Rot PLA" (matte), "Silber Silk" (silk) and an unnamed wood filament, with one box.

`v11/texture.fission` is the first file with a surface structure (AP-4.7d): leather, 0.5 mm deep, size 3 mm,
random number 42, on top of a box. Its volume is checked: the height functions must not change.

`v11/emboss.fission` is the first file with lettering on a face (AP-4.4b): "Größe" and "12" in two lines, engraved
0.4 mm deep into the top of a box, aligned left and bent by 30 degrees.

`v11/logo.fission` is the first file with a logo on a face (AP-4.4e): the embedded drawing `ring.svg`, 30 mm wide and
1 mm high on the top of a box.

`v11/starGenerator.fission` (6 points) and `v11/gear.fission` (24 teeth, module 1) are the first
files with a step of a generator (AP-4.8); all other values are the defaults. The same for
`v11/boxWithLid.fission` (sliding lid, two bodies), `v11/vase.fission` (6 corners),
`v11/bauble.fission` (2 rings, two bodies) and `v11/snowflake.fission` (pattern number 12).

`v11/melted.fission` is the first file with a step `smoothCombine` (AP-4.2): a star with 8 points and a
ball that flow into each other with a softness of 2.5 mm.

`v12/docked.fission` is the first file with a group and a step `dock` (AP-5.3): a ball 1.5 mm away from
tip 2 of a star, both steps in the group "Öse" that names the building block `eyelet`, version 3.

`v13/kit.fission` is the first file with a group that a kit made (AP-5.8): the kit `tag` of the tests
with the option "Scheibe"; the person has moved its drill to x = 3.

`v13/motif.fission` is the first file with a step `motif` (AP-5.9): a drawing of three layers engraved
into a box, 20 mm wide, the third layer 0.5 mm deep; one entry colours all faces of the second layer.

`v14/vase.fission` is the first file whose vase says where belly and neck are (AP-5.11): 30 and 70 percent, round at
the foot, six fluted corners at the top, a floor of 3 mm and a lip of 2 mm.
