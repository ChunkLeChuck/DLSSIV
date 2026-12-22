"""Adds the "DLSS Mode" and "DLSS Sharpness" rows to the game's Graphics tab (read by source/menu_options.h).

    python tools/add-menu-rows.py "<game folder>"            add the rows
    python tools/add-menu-rows.py "<game folder>" --remove   put the saved originals back

<game folder> holds GTAIV.exe and FusionFix's "update" folder. Every frontend_menus.xml under "update" (the base game's, TLAD's
and TBoGT's) is changed in place, after a copy beside it named frontend_menus.xml.before-dlss-rows. A file that has the rows is
left alone. Nothing is written unless every file can be changed. FusionFix updates replace these files: run this again after one.
"""
import os, re, sys
import xml.dom.minidom

SAVED = '.before-dlss-rows'
MODES = (b'DLAA', b'Quality', b'Balanced', b'Performance', b'Ultra Perf')      # quality=0..4 in DLSS-IV.cfg
ROW = re.compile(rb'([ \t]*)<optionspc action="MENUOPT_ADJUST" label="Antialiasing"[^\r\n]*(\r?\n)')
LIST = re.compile(rb'([ \t]*)<menupc enum="MENU_DISPLAY_ANTIALIASING">.*?</menupc>[ \t]*(\r?\n)', re.S)


def add_rows(m):
    i, n = m[1], m[2]
    return (m[0]
        + i + b'<optionspc action="MENUOPT_ADJUST" label="DLSS Mode" value="PREF_FRAME_LIMITER" scaler="5" displayValue="MENU_DISPLAY_EXTRA_0" />' + n
        + i + b'<optionspc action="MENUOPT_ADJUST" label="DLSS Sharpness" value="PREF_BASS" scaler="101" displayValue="MENU_DISPLAY_VALUE_SLIDERBAR" />' + n)


def add_list(m):
    i, n = m[1], m[2]
    out = m[0] + n + i + b'<menupc enum="MENU_DISPLAY_EXTRA_0">' + n
    for k, t in enumerate(MODES):
        out += i + b'    <options text="' + t + b'" action="ACTION_NONE" value="%d" />' % k + n
    return out + i + b'</menupc>' + n


def changed(data):
    """The new file, None if it has the rows, or a ValueError."""
    if b'label="DLSS Mode"' in data:
        return None
    if b'"MENU_DISPLAY_EXTRA_0"' in data:
        raise ValueError('MENU_DISPLAY_EXTRA_0 is already used by something else')
    out, rows = ROW.subn(add_rows, data)
    out, lists = LIST.subn(add_list, out)
    if rows != 2 or lists != 1:
        raise ValueError('expected 2 Antialiasing rows and 1 value list, found %d and %d: another FusionFix version?' % (rows, lists))
    xml.dom.minidom.parseString(out)
    return out


def main():
    args = [a for a in sys.argv[1:] if a != '--remove']
    if len(args) != 1:
        print(__doc__); return 2
    update = os.path.join(args[0], 'update')
    files = [os.path.join(d, f) for d, _, fs in os.walk(update) for f in fs if f.lower() == 'frontend_menus.xml']
    if not files:
        print('No frontend_menus.xml under "%s": is this the game folder, with FusionFix installed?' % update); return 1
    if '--remove' in sys.argv:
        for p in files:
            if os.path.exists(p + SAVED):
                os.replace(p + SAVED, p); print('put back  ' + p)
            else:
                print('no saved original, left alone  ' + p)
        return 0
    todo = []
    for p in files:
        with open(p, 'rb') as f:
            data = f.read()
        try:
            new = changed(data)
        except Exception as e:
            print('%s: %s\nNothing was changed.' % (p, e)); return 1
        if new is None:
            print('has the rows  ' + p)
        else:
            todo.append((p, data, new))
    for p, data, new in todo:
        with open(p + SAVED, 'wb') as f:
            f.write(data)
        with open(p, 'wb') as f:
            f.write(new)
        print('changed  ' + p)
    return 0


if __name__ == '__main__':
    sys.exit(main())
