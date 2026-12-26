// SPDX-License-Identifier: GPL-2.0-or-later
// Puts writing onto the pages of a PDF: "stamp 0,3,7" takes the PDF as its open file 3 and, from its standard input, another one with a
// page of writing for each of these; the result goes to its standard output. Documents come from strangers, so this runs in the sandbox
// of shell/src/document.cpp. The writing becomes a part of the pages: comments, which PDFs know too, are not shown everywhere.
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/resource.h>

// How many states a page saves and never takes back. In them, what comes after the page could be anywhere.
class Open : public QPDFObjectHandle::ParserCallbacks {
public:
    int count = 0;
    void handleObject(QPDFObjectHandle o) override
    {
        if (!o.isOperator())
            return;
        if (o.getOperatorValue() == "q")
            count++;
        else if (o.getOperatorValue() == "Q" && count > 0)
            count--;
    }
    void handleEOF() override {}
};

int main(int argc, char *argv[])
try {
    const rlimit memory{600u << 20, 600u << 20}, none{0, 0};
    setrlimit(RLIMIT_DATA, &memory);
    setrlimit(RLIMIT_CORE, &none);
    const std::string writing{std::istreambuf_iterator<char>(std::cin), {}};
    FILE *file = fdopen(3, "rb");
    if (argc != 2 || !file || fseek(file, 0, SEEK_SET))
        return 2;
    QPDF doc, over;
    doc.setSuppressWarnings(true);
    doc.processFile("document", file, false);
    over.processMemoryFile("writing", writing.data(), writing.size());

    // The fields of a form lie over the page, and would hide what is written on them.
    QPDFPageDocumentHelper all(doc);
    if (QPDFAcroFormDocumentHelper form(doc); form.hasAcroForm()) {
        form.generateAppearancesIfNeeded();
        all.flattenAnnotations(0, an_invisible | an_hidden);
    }
    auto pages = all.getAllPages();
    auto sheets = QPDFPageDocumentHelper(over).getAllPages();
    std::istringstream numbers(argv[1]);
    std::string number;
    for (auto &sheet : sheets) {
        if (!std::getline(numbers, number, ','))
            return 2;
        auto &page = pages.at(std::stoul(number));
        auto drawing = doc.copyForeignObject(sheet.getFormXObjectForPage());
        // Only what is seen of the page is a page to Reader.
        auto seen = page.getCropBox().getArrayAsRectangle();
        const auto whole = page.getMediaBox().getArrayAsRectangle();
        const decltype(seen) both(std::max(seen.llx, whole.llx), std::max(seen.lly, whole.lly), std::min(seen.urx, whole.urx), std::min(seen.ury, whole.ury));
        if (both.urx > both.llx && both.ury > both.lly)
            seen = both;
        auto resources = page.getAttribute("/Resources", true);
        if (!resources.isDictionary()) {
            resources = QPDFObjectHandle::newDictionary();
            page.getObjectHandle().replaceKey("/Resources", resources);
        }
        int suffix = 1;
        const std::string name = resources.getUniqueResourceName("/Writing", suffix);
        const std::string place = page.placeFormXObject(drawing, name, seen, true, true, true); // turned as the page is, and as large
        if (place.empty())
            return 3;
        resources.mergeResources(QPDFObjectHandle::parse("<< /XObject << >> >>"));
        resources.getKey("/XObject").replaceKey(name, drawing);
        Open open;
        page.parseContents(&open);
        std::string back = "\n";
        for (int i = 0; i <= std::min(open.count, 1000); i++)
            back += "Q\n";
        page.addPageContents(doc.newStream("q\n"), true);
        page.addPageContents(doc.newStream(back + place), false);
    }
    QPDFWriter out(doc);
    out.setOutputFile("result", stdout, false);
    out.write();
    return fflush(stdout) ? 1 : 0;
} catch (const std::exception &) {
    return 1;
}
