# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes small PDFs for the tests: pages with a coloured bar and text, a table of contents, and links to pages."""


def make_pdf(path, pages, size=(595, 842), outline=(), links=()):
    """pages: (heading, [lines], (r, g, b)); outline: (title, page); links: (from page, to page), over the first line."""
    objects = []
    add = lambda text: objects.append(text if isinstance(text, bytes) else text.encode("latin-1")) or len(objects)
    escape = lambda t: t.replace("\\", r"\\").replace("(", r"\(").replace(")", r"\)")
    w, h = size
    catalog, tree, font, bold = add(""), add(""), add("<</Type/Font/Subtype/Type1/BaseFont/Times-Roman/Encoding/WinAnsiEncoding>>"), add("<</Type/Font/Subtype/Type1/BaseFont/Helvetica-Bold/Encoding/WinAnsiEncoding>>")
    first = len(objects) + 1
    for n, (heading, lines, colour) in enumerate(pages):
        body = f"{colour[0]} {colour[1]} {colour[2]} rg 0 {h - 60} {w} 60 re f 0 g BT /B 26 Tf 60 {h - 120} Td ({escape(heading)}) Tj ET BT /F 13 Tf 18 TL 60 {h - 160} Td "
        body += " ".join(f"({escape(l)}) Tj T*" for l in lines) + " ET"
        targets = [b for a, b in links if a == n]
        notes = "/Annots[" + "".join(f"<</Type/Annot/Subtype/Link/Border[0 0 0]/Rect[60 {h - 166} 300 {h - 146}]/Dest[{first + 2 * b} 0 R/Fit]>>" for b in targets) + "]" if targets else ""
        add(f"<</Type/Page/Parent {tree} 0 R/MediaBox[0 0 {w} {h}]/Resources<</Font<</F {font} 0 R/B {bold} 0 R>>>>/Contents {first + 2 * n + 1} 0 R{notes}>>")
        add(f"<</Length {len(body.encode('latin-1'))}>>stream\n{body}\nendstream")
    objects[tree - 1] = f"<</Type/Pages/Count {len(pages)}/Kids[{' '.join(f'{first + 2 * n} 0 R' for n in range(len(pages)))}]>>".encode()
    extra = ""
    if outline:
        root = len(objects) + 1
        add(f"<</Type/Outlines/First {root + 1} 0 R/Last {root + len(outline)} 0 R/Count {len(outline)}>>")
        for i, (title, page) in enumerate(outline):
            around = (f"/Prev {root + i} 0 R" if i else "") + (f"/Next {root + i + 2} 0 R" if i + 1 < len(outline) else "")
            add(f"<</Title({escape(title)})/Parent {root} 0 R/Dest[{first + 2 * page} 0 R/Fit]{around}>>")
        extra = f"/Outlines {root} 0 R"
    objects[catalog - 1] = f"<</Type/Catalog/Pages {tree} 0 R{extra}>>".encode()
    out, places = b"%PDF-1.5\n", []
    for i, o in enumerate(objects, 1):
        places.append(len(out)); out += b"%d 0 obj\n" % i + o + b"\nendobj\n"
    table = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objects) + 1) + b"".join(b"%010d 00000 n \n" % p for p in places)
    out += b"trailer<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (len(objects) + 1, table)
    with open(path, "wb") as f:
        f.write(out)
