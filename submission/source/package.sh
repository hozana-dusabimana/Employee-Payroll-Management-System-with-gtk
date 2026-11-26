#!/bin/bash
# ---------------------------------------------------------------
# package.sh - makes a ready-to-run copy of the program that works
# on any Windows PC (no compiler, no MSYS2 needed).
#
# Run it from the MSYS2 UCRT64 terminal (or Git Bash):
#     bash package.sh
# Result: folder  dist/PayrollSystem  and  dist/PayrollSystem.zip
# ---------------------------------------------------------------
set -e
MSYS=/d/mysys/ucrt64            # where MSYS2 UCRT64 is installed
export PATH=$MSYS/bin:$PATH
OUT=dist/PayrollSystem

rm -rf dist
mkdir -p "$OUT"

# 1. Compile. -mwindows = no black console window behind the program.
gcc -Wall -O2 -mwindows -o "$OUT/payroll.exe" main.c payroll.c $(pkg-config --cflags --libs gtk+-3.0)

# 2. Copy every DLL the program needs (ldd lists them; keep only MSYS2 ones)
copy_dlls() {
    ldd "$1" | grep -i "$MSYS" | awk '{print $3}' | while read dll; do
        cp -n "$dll" "$OUT/" 2>/dev/null || true
    done
}
copy_dlls "$OUT/payroll.exe"

# 3. Image loaders (GTK needs them to draw icons) + their DLLs
LOADERS=lib/gdk-pixbuf-2.0/2.10.0
mkdir -p "$OUT/$LOADERS/loaders"
cp $MSYS/$LOADERS/loaders/*.dll "$OUT/$LOADERS/loaders/"
for f in "$OUT/$LOADERS/loaders/"*.dll; do copy_dlls "$f"; done
cp $MSYS/$LOADERS/loaders.cache "$OUT/$LOADERS/"    # it already uses relative paths

# 4. Icons and settings used by GTK
mkdir -p "$OUT/share/icons" "$OUT/share/glib-2.0/schemas"
cp -r $MSYS/share/icons/Adwaita $MSYS/share/icons/hicolor "$OUT/share/icons/"
cp $MSYS/share/glib-2.0/schemas/gschemas.compiled "$OUT/share/glib-2.0/schemas/"

# 5. Instructions for the user + sample data (6 employees, November 2026 payroll)
cp README.md "$OUT/README.md"
cp sample_data/*.dat "$OUT/" 2>/dev/null || true

# 6. Zip it
(cd dist && powershell -NoProfile -Command "Compress-Archive -Path PayrollSystem -DestinationPath PayrollSystem.zip -Force")
echo "Done: $OUT ($(du -sh $OUT | cut -f1))"
