# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes small EPUBs for the tests: chapters of XHTML, a table of contents, a cover, perhaps a lock."""
import struct
import zipfile
import zlib


def png(w, h, colour):
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress((b"\0" + bytes(colour) * w) * h)) + chunk(b"IEND", b"")


def make_epub(path, title, chapters, ncx=False, locked=False, cover=(0, 0, 255), extra=()):
    """chapters: (heading, XHTML of the body). The cover is a picture and the first thing in the book."""
    names = [f"text/chapter {n + 1}.xhtml" for n in range(len(chapters))]
    url = lambda n: names[n].replace(" ", "%20")
    items = "".join(f'<item id="c{n}" href="{url(n)}" media-type="application/xhtml+xml"/>' for n in range(len(names)))
    spine = "".join(f'<itemref idref="c{n}"/>' for n in range(len(names)))
    toc = '<item id="toc" href="toc.ncx" media-type="application/x-dtbncx+xml"/>' if ncx else '<item id="toc" href="nav.xhtml" properties="nav" media-type="application/xhtml+xml"/>'
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(zipfile.ZipInfo("mimetype"), "application/epub+zip")
        z.writestr("META-INF/container.xml", '<?xml version="1.0"?><container xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="OEBPS/book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
        z.writestr("OEBPS/book.opf", f'<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>{title}</dc:title><meta name="cover" content="front"/></metadata>'
                   f'<manifest><item id="front" href="images/front.png" media-type="image/png"/><item id="cover" href="cover.xhtml" media-type="application/xhtml+xml"/>{toc}{items}</manifest><spine toc="toc"><itemref idref="cover"/>{spine}</spine></package>')
        z.writestr("OEBPS/images/front.png", png(300, 420, cover))
        z.writestr("OEBPS/cover.xhtml", '<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>Cover</title></head><body><svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 300 420"><image width="300" height="420" xlink:href="images/front.png"/></svg></body></html>')
        z.writestr("OEBPS/style.css", "/* {} */ @media print { p { color: red } } p.loud { font-weight: bold; color: #ff0000; font-size: 90px } body { background: black; color: white }")
        if ncx:
            z.writestr("OEBPS/toc.ncx", '<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/"><navMap>' + "".join(f'<navPoint><navLabel><text>{h}</text></navLabel><content src="{url(n)}"/></navPoint>' for n, (h, _) in enumerate(chapters)) + "</navMap></ncx>")
        else:
            z.writestr("OEBPS/nav.xhtml", '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body><nav epub:type="toc"><ol>' + "".join(f'<li><a href="{url(n)}"><b>{h}</b></a></li>' for n, (h, _) in enumerate(chapters)) + '</ol></nav><nav epub:type="landmarks"><ol><li><a href="cover.xhtml">Cover</a></li></ol></nav></body></html>')
        for n, (heading, body) in enumerate(chapters):
            z.writestr(f"OEBPS/{names[n]}", f'<?xml version="1.0" encoding="utf-8"?><!DOCTYPE html><html xmlns="http://www.w3.org/1999/xhtml"><head><title/><link rel="stylesheet" href="../style.css"/><script>alert(1)</script></head><body><h1>{heading}</h1>{body}</body></html>')
        for name, data in extra:
            z.writestr(name, data)
        if locked:
            z.writestr("META-INF/encryption.xml", f'<encryption xmlns="urn:oasis:names:tc:opendocument:xmlns:container" xmlns:enc="http://www.w3.org/2001/04/xmlenc#"><enc:EncryptedData><enc:CipherData><enc:CipherReference URI="OEBPS/{url(0)}"/></enc:CipherData></enc:EncryptedData></encryption>')
