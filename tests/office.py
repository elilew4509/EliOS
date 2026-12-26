# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes small Word and PowerPoint files for the tests, and asks Reader's helper about documents without a screen."""
import json, os, subprocess, zipfile
from epub import png
from harness import BUILD

W = 'xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" xmlns:m="http://schemas.openxmlformats.org/officeDocument/2006/math" xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main"'
REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/"


def relations(*targets):
    return '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">' + "".join(f'<Relationship Id="r{n + 1}" Type="{REL}{kind}" Target="{to}"/>' for n, (kind, to) in enumerate(targets)) + "</Relationships>"


def p(text, style="", more=""):
    return f'<w:p><w:pPr>{f"""<w:pStyle w:val="{style}"/>""" if style else ""}{more}</w:pPr><w:r><w:t xml:space="preserve">{text}</w:t></w:r></w:p>'


def item(text, level=0): return p(text, more=f'<w:numPr><w:ilvl w:val="{level}"/><w:numId w:val="1"/></w:numPr>')


def word_parts(body, notes=""):
    style = lambda id, name, more="": f'<w:style w:type="paragraph" w:styleId="{id}"><w:name w:val="{name}"/>{more}</w:style>'
    level = lambda n, format, text: f'<w:lvl w:ilvl="{n}"><w:start w:val="1"/><w:numFmt w:val="{format}"/><w:lvlText w:val="{text}"/></w:lvl>'
    return {
        "[Content_Types].xml": "<Types/>", "_rels/.rels": relations(("officeDocument", "word/document.xml")),
        "word/_rels/document.xml.rels": relations(("styles", "styles.xml"), ("numbering", "numbering.xml"), ("footnotes", "footnotes.xml"), ("image", "media/a.png")),
        "word/styles.xml": f"<w:styles {W}>{style('H1', 'heading 1')}{style('H2', 'heading 2')}{style('Mine', 'My heading', '<w:basedOn w:val=~H2~/>'.replace('~', chr(34)))}{style('T', 'Title')}</w:styles>",
        "word/numbering.xml": f"<w:numbering {W}><w:abstractNum w:abstractNumId=\"0\">{level(0, 'decimal', '%1.')}{level(1, 'lowerLetter', '%1.%2)')}</w:abstractNum><w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num></w:numbering>",
        "word/footnotes.xml": f"<w:footnotes {W}><w:footnote w:id=\"2\">{p(notes)}</w:footnote></w:footnotes>", "word/media/a.png": png(300, 200, (0, 0, 255)),
        "word/document.xml": f'<?xml version="1.0" encoding="UTF-8"?><w:document {W}><w:body>{body}</w:body></w:document>',
    }


def slide_parts(slides):
    """slides: (title, [(level, text)], notes)"""
    shape = lambda kind, text: f'<p:sp><p:nvSpPr><p:nvPr><p:ph type="{kind}"/></p:nvPr></p:nvSpPr><p:txBody>{text}</p:txBody></p:sp>'
    line = lambda text, level=0: f'<a:p><a:pPr lvl="{level}"/><a:r><a:rPr b="0"/><a:t>{text}</a:t></a:r></a:p>'
    page = lambda kind, shapes: f"<p:{kind} {W}><p:cSld><p:spTree>{shapes}</p:spTree></p:cSld></p:{kind}>"
    out = {"[Content_Types].xml": "<Types/>", "_rels/.rels": relations(("officeDocument", "/ppt/presentation.xml")),
           "ppt/presentation.xml": f"<p:presentation {W}><p:sldIdLst>" + "".join(f'<p:sldId id="{256 + n}" r:id="r{n + 1}"/>' for n in range(len(slides))) + "</p:sldIdLst></p:presentation>",
           "ppt/_rels/presentation.xml.rels": relations(*[("slide", f"slides/slide{len(slides) - n}.xml") for n in range(len(slides))])}  # the order is not that of the names
    for n, (title, lines, notes) in enumerate(slides):
        name = f"slide{len(slides) - n}.xml"
        out[f"ppt/slides/{name}"] = page("sld", shape("title", line(title)) + shape("body", "".join(line(t, l) for l, t in lines)))
        out[f"ppt/slides/_rels/{name}.rels"] = relations(("notesSlide", f"../notesSlides/n{n}.xml")); out[f"ppt/notesSlides/n{n}.xml"] = page("notes", shape("body", line(notes)))
    return out


def save(path, parts):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in parts.items(): z.writestr(name, data)


class Helper:
    """shell/pages/pages.cpp by itself, with the document as its open file 3."""
    def __init__(self, path):
        with open(path, "rb") as f:
            def child(): os.dup2(f.fileno(), 3); os.set_inheritable(3, True)
            self.p = subprocess.Popen([f"{BUILD}/shell/pages"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, preexec_fn=child, close_fds=False)
        self.first = self.line(); self.info = json.loads(self.first[5:]) if self.first.startswith("info ") else None
    def line(self): return self.p.stdout.readline().decode().rstrip("\n")
    def ask(self, text): self.p.stdin.write(text.encode() + b"\n"); self.p.stdin.flush()
    def find(self, text):
        """The pages it is on, with the places."""
        found, at = {}, 0
        while at is not None:
            self.ask(f"find {at} {text}"); at = None
            while not (l := self.line()).startswith(("end", "next")):
                assert l.startswith("found "), l
                _, page, places = l.split(" ", 2); found[int(page)] = json.loads(places)
            if l.startswith("next"): at = int(l.split()[1])
        return found
    def draw(self, page, width=300):
        self.ask(f"render {page} {width} 0 0 0 0"); l = self.line()
        if not l.startswith("image"): return None
        w, h = map(int, l.split()[1:]); return w, h, self.p.stdout.read(w * h * 4)
    def end(self): self.p.stdin.close(); self.p.stdout.close(); return self.p.wait(20)
