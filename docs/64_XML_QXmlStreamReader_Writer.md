# 64. XML: QXmlStreamReader / QXmlStreamWriter

**Architecture** — ASCII diagram showing how all three APIs connect to the same `QIODevice` sources, with the token stream each one produces/consumes.

**QXmlStreamReader** — Token-type reference table, a complete `XmlReader` class that parses a `<library>` XML file, namespace handling, reading from `QByteArray` network data, and the difference between `readElementText()` vs manual extraction.

**QXmlStreamWriter** — A matching `XmlWriter` class, advanced features (CDATA, processing instructions, empty elements, namespaces), and a full round-trip transform example that copies XML while uppercasing all `<title>` values.

**QDomDocument** — ASCII tree diagram of the DOM model, reading with `elementsByTagName()`, programmatic construction, and in-place editing (update/remove nodes).

**Advanced Topics** — Structured error handling, incremental/chunked parsing for network streams, atomic writes with `QSaveFile`, and a state-machine pattern for deeply nested documents.

**Summary** — A side-by-side ASCII comparison table of all three APIs, a common pitfalls list, best practices, and a full API cheat-sheet for quick reference.

---

## Table of Contents

1. [Overview](#overview)
2. [Qt XML Architecture](#qt-xml-architecture)
3. [QXmlStreamReader – SAX-Style Parsing](#qxmlstreamreader--sax-style-parsing)
4. [QXmlStreamWriter – XML Generation](#qxmlstreamwriter--xml-generation)
5. [QDomDocument – DOM Approach](#qdomdocument--dom-approach)
6. [Comparing Approaches](#comparing-approaches)
7. [Advanced Topics](#advanced-topics)
8. [Summary](#summary)

---

## Overview

Qt provides three complementary APIs for working with XML data:

| API | Style | Memory | Use Case |
|-----|-------|--------|----------|
| `QXmlStreamReader` | Pull / SAX-like | Low (streaming) | Large files, read-once |
| `QXmlStreamWriter` | Streaming write | Low (streaming) | Generating XML output |
| `QDomDocument` | DOM (tree) | High (whole tree in RAM) | Random access, editing |

All three are in the **Qt XML** module. Add to your `.pro` file:

```
QT += xml
```

Or in CMake:

```cmake
find_package(Qt6 REQUIRED COMPONENTS Xml)
target_link_libraries(MyApp PRIVATE Qt6::Xml)
```

---

## Qt XML Architecture

```
┌─────────────────────────────────────────────────────────────────────┐
│                        XML Data Sources                             │
│                                                                     │
│   ┌──────────────┐   ┌──────────────┐   ┌──────────────────────┐    │
│   │  QFile /     │   │  QByteArray  │   │   QNetworkReply /    │    │
│   │  QIODevice   │   │  (in-memory) │   │   QBuffer            │    │
│   └──────┬───────┘   └──────┬───────┘   └───────────┬──────────┘    │
│          └─────────────────┬┘                       │               │
│                            ▼                        │               │
│                    ┌───────────────┐                │               │
│                    │  setDevice()  │◄───────────────┘               │
│                    └───────┬───────┘                                │
│                            │                                        │
│         ┌──────────────────┴──────────────────────┐                 │
│         ▼                                         ▼                 │
│  ┌──────────────────┐                   ┌──────────────────────┐    │
│  │ QXmlStreamReader │                   │  QXmlStreamWriter    │    │
│  │                  │                   │                      │    │
│  │  Token-by-Token  │                   │  Streaming Output    │    │
│  │  Pull Parsing    │                   │  with indentation    │    │
│  │                  │                   │                      │    │
│  │  Token Types:    │                   │  writeStartElement() │    │
│  │  - StartDocument │                   │  writeAttribute()    │    │
│  │  - StartElement  │                   │  writeCharacters()   │    │
│  │  - Characters    │                   │  writeEndElement()   │    │
│  │  - Comment       │                   │  writeComment()      │    │
│  │  - EndElement    │                   │  writeCData()        │    │
│  │  - EndDocument   │                   │                      │    │
│  └──────────────────┘                   └──────────────────────┘    │
│                                                                     │
│                   ┌──────────────────────────┐                      │
│                   │      QDomDocument        │                      │
│                   │  (Full DOM Tree in RAM)  │                      │
│                   │                          │                      │
│                   │  QDomElement             │                      │
│                   │  QDomAttr                │                      │
│                   │  QDomText                │                      │
│                   │  QDomNodeList            │                      │
│                   └──────────────────────────┘                      │
└─────────────────────────────────────────────────────────────────────┘
```

---

## QXmlStreamReader – SAX-Style Parsing

### How Token-Based Parsing Works

`QXmlStreamReader` reads an XML document incrementally, emitting one **token** at a time.
You drive it with a `while` loop and a `switch` on the current token type.

```
XML Input:                          Token Stream:
──────────────────                  ──────────────────────────────────
<?xml version="1.0"?>      ──►      StartDocument
<library>                  ──►      StartElement  ("library")
  <book id="1">            ──►      StartElement  ("book", attrs:{id="1"})
    <title>Qt 6</title>    ──►      StartElement  ("title")
                           ──►      Characters    ("Qt 6")
                           ──►      EndElement    ("title")
    <author>Blanchette     ──►      StartElement  ("author")
    </author>              ──►      Characters    ("Blanchette")
  </book>                  ──►      EndElement    ("author")
</library>                 ──►      EndElement    ("book")
                           ──►      EndElement    ("library")
                           ──►      EndDocument
```

### Basic Reading Example

```cpp
// book.h
struct Book {
    QString id;
    QString title;
    QString author;
    int     year = 0;
};
```

```cpp
// xmlreader.h
#pragma once
#include <QList>
#include <QXmlStreamReader>
#include "book.h"

class XmlReader
{
public:
    bool load(const QString &filePath, QList<Book> &books);

private:
    Book parseBook(QXmlStreamReader &xml);
};
```

```cpp
// xmlreader.cpp
#include "xmlreader.h"
#include <QFile>
#include <QDebug>

bool XmlReader::load(const QString &filePath, QList<Book> &books)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Cannot open file:" << filePath;
        return false;
    }

    QXmlStreamReader xml(&file);

    while (!xml.atEnd() && !xml.hasError()) {
        QXmlStreamReader::TokenType token = xml.readNext();

        if (token == QXmlStreamReader::StartElement) {
            if (xml.name() == u"book") {
                books.append(parseBook(xml));
            }
        }
    }

    if (xml.hasError()) {
        qWarning() << "XML parse error at line"
                   << xml.lineNumber() << ":"
                   << xml.errorString();
        return false;
    }

    file.close();
    return true;
}

Book XmlReader::parseBook(QXmlStreamReader &xml)
{
    Book book;

    // Read the 'id' attribute from <book id="...">
    QXmlStreamAttributes attrs = xml.attributes();
    book.id = attrs.value(u"id").toString();

    // Advance into child elements until we hit </book>
    while (!xml.atEnd()) {
        xml.readNext();

        if (xml.isStartElement()) {
            const QStringView name = xml.name();

            if (name == u"title") {
                book.title = xml.readElementText();
            } else if (name == u"author") {
                book.author = xml.readElementText();
            } else if (name == u"year") {
                book.year = xml.readElementText().toInt();
            }
        } else if (xml.isEndElement() && xml.name() == u"book") {
            break;  // done with this <book> element
        }
    }

    return book;
}
```

### Sample XML Input

```xml
<?xml version="1.0" encoding="UTF-8"?>
<library>
    <book id="1">
        <title>Qt 6 C++ GUI Programming Cookbook</title>
        <author>Lee Zhi Eng</author>
        <year>2022</year>
    </book>
    <book id="2">
        <title>C++ GUI Programming with Qt 4</title>
        <author>Blanchette &amp; Summerfield</author>
        <year>2008</year>
    </book>
</library>
```

### Using readElementText() vs Manual Extraction

```cpp
// readElementText() – convenience: reads text, skips nested elements, returns it
QString title = xml.readElementText();  // advances past </title> automatically

// Manual extraction – needed when you care about mixed content
while (!xml.atEnd()) {
    xml.readNext();
    if (xml.isCharacters() && !xml.isWhitespace()) {
        text += xml.text().toString();
    } else if (xml.isEndElement()) {
        break;
    }
}
```

### Namespaces

```cpp
// Enable namespace processing (default is off for performance)
// QXmlStreamReader handles namespaces automatically if you use
// qualifiedName() / namespaceUri() / localName()

xml.readNextStartElement();
qDebug() << "Namespace URI:" << xml.namespaceUri();
qDebug() << "Local name:   " << xml.name();
qDebug() << "Qualified:    " << xml.qualifiedName();

// Example: <svg:rect xmlns:svg="http://www.w3.org/2000/svg" />
// namespaceUri() → "http://www.w3.org/2000/svg"
// name()         → "rect"
// qualifiedName()→ "svg:rect"
```

### Reading from a QByteArray (Network Data)

```cpp
QByteArray xmlData = reply->readAll();   // from QNetworkReply
QXmlStreamReader xml(xmlData);

while (!xml.atEnd()) {
    if (xml.readNextStartElement()) {
        if (xml.name() == u"item") {
            processItem(xml);
        } else {
            xml.skipCurrentElement();   // skip unrecognised elements cleanly
        }
    }
}
```

### QXmlStreamReader Token Types Reference

```
TokenType               Meaning
─────────────────────── ────────────────────────────────────────────────
NoToken                 readNext() not yet called
Invalid                 An error occurred
StartDocument           <?xml version="1.0"?>
EndDocument             End of stream
StartElement            Opening tag  <foo attr="val">
EndElement              Closing tag  </foo>
Characters              Text or CDATA content between tags
Comment                 <!-- ... -->
DTD                     <!DOCTYPE ...>
EntityReference         &entity; (unexpanded)
ProcessingInstruction   <?pi target data?>
```

---

## QXmlStreamWriter – XML Generation

`QXmlStreamWriter` writes well-formed XML to any `QIODevice` or a `QString`.
It handles escaping, encoding declarations, and optional pretty-printing automatically.

### Basic Writing Example

```cpp
// xmlwriter.h
#pragma once
#include <QList>
#include <QString>
#include "book.h"

class XmlWriter
{
public:
    bool save(const QString &filePath, const QList<Book> &books);
    QString toXmlString(const QList<Book> &books);

private:
    void writeBooks(QXmlStreamWriter &xml, const QList<Book> &books);
};
```

```cpp
// xmlwriter.cpp
#include "xmlwriter.h"
#include <QFile>
#include <QXmlStreamWriter>
#include <QDebug>

bool XmlWriter::save(const QString &filePath, const QList<Book> &books)
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "Cannot write file:" << filePath;
        return false;
    }

    QXmlStreamWriter xml(&file);
    xml.setAutoFormatting(true);         // enable pretty-print indentation
    xml.setAutoFormattingIndent(4);      // 4 spaces per level (default: -1 = tab)

    writeBooks(xml, books);

    file.close();
    return !xml.hasError();
}

QString XmlWriter::toXmlString(const QList<Book> &books)
{
    QString result;
    QXmlStreamWriter xml(&result);
    xml.setAutoFormatting(true);
    writeBooks(xml, books);
    return result;
}

void XmlWriter::writeBooks(QXmlStreamWriter &xml, const QList<Book> &books)
{
    xml.writeStartDocument("1.0");           // <?xml version="1.0" encoding="UTF-8"?>
    xml.writeStartElement("library");        // <library>

    xml.writeComment("Generated by Qt XmlWriter example");

    for (const Book &book : books) {
        xml.writeStartElement("book");       // <book>
        xml.writeAttribute("id", book.id);   //   id="..."

        xml.writeTextElement("title",  book.title);   // <title>...</title>
        xml.writeTextElement("author", book.author);
        xml.writeTextElement("year",   QString::number(book.year));

        xml.writeEndElement();               // </book>
    }

    xml.writeEndElement();                   // </library>
    xml.writeEndDocument();
}
```

### Generated XML Output

```xml
<?xml version="1.0" encoding="UTF-8"?>
<library>
    <!--Generated by Qt XmlWriter example-->
    <book id="1">
        <title>Qt 6 C++ GUI Programming Cookbook</title>
        <author>Lee Zhi Eng</author>
        <year>2022</year>
    </book>
    <book id="2">
        <title>C++ GUI Programming with Qt 4</title>
        <author>Blanchette &amp; Summerfield</author>
        <year>2008</year>
    </book>
</library>
```

> Note: `&` in the author name is **automatically escaped** to `&amp;` — you never need to do this yourself.

### Advanced Writer Features

```cpp
// Namespaces
xml.writeNamespace("http://www.w3.org/2000/svg", "svg");
xml.writeStartElement("http://www.w3.org/2000/svg", "svg");   // <svg:svg ...>
xml.writeAttribute("width",  "800");
xml.writeAttribute("height", "600");
xml.writeEndElement();

// CDATA sections (raw text, no escaping)
xml.writeStartElement("script");
xml.writeCDATA("if (a < b && c > d) { doSomething(); }");
xml.writeEndElement();
// → <script><![CDATA[if (a < b && c > d) { doSomething(); }]]></script>

// Processing instructions
xml.writeProcessingInstruction("xml-stylesheet",
                               "type=\"text/xsl\" href=\"style.xsl\"");

// Empty elements
xml.writeEmptyElement("br");   // <br/>

// Characters / entity references
xml.writeEntityReference("amp");   // inserts &amp;
xml.writeCharacters("Plain text, < and > are auto-escaped");
```

### Round-Trip: Reader → Transform → Writer

```cpp
// Filter an XML file: copy it, uppercasing all <title> values
void uppercaseTitles(const QString &inPath, const QString &outPath)
{
    QFile inFile(inPath);
    QFile outFile(outPath);
    inFile.open(QIODevice::ReadOnly);
    outFile.open(QIODevice::WriteOnly);

    QXmlStreamReader reader(&inFile);
    QXmlStreamWriter writer(&outFile);
    writer.setAutoFormatting(true);

    bool insideTitle = false;

    while (!reader.atEnd()) {
        reader.readNext();

        switch (reader.tokenType()) {
        case QXmlStreamReader::StartDocument:
            writer.writeStartDocument();
            break;
        case QXmlStreamReader::EndDocument:
            writer.writeEndDocument();
            break;
        case QXmlStreamReader::StartElement:
            insideTitle = (reader.name() == u"title");
            writer.writeStartElement(reader.namespaceUri().toString(),
                                     reader.name().toString());
            writer.writeAttributes(reader.attributes());
            break;
        case QXmlStreamReader::EndElement:
            writer.writeEndElement();
            insideTitle = false;
            break;
        case QXmlStreamReader::Characters:
            if (!reader.isWhitespace()) {
                QString text = reader.text().toString();
                writer.writeCharacters(insideTitle ? text.toUpper() : text);
            }
            break;
        case QXmlStreamReader::Comment:
            writer.writeComment(reader.text().toString());
            break;
        default:
            break;
        }
    }
}
```

---

## QDomDocument – DOM Approach

`QDomDocument` loads the **entire** XML document into a tree of `QDomNode` objects.
This allows random access, searching, and in-place editing — at the cost of memory.

```
DOM Tree for <library> example:
────────────────────────────────────────────────────────────────
QDomDocument
└── QDomElement  "library"
    ├── QDomElement  "book"  [attr: id="1"]
    │   ├── QDomElement  "title"
    │   │   └── QDomText  "Qt 6 C++ GUI Programming Cookbook"
    │   ├── QDomElement  "author"
    │   │   └── QDomText  "Lee Zhi Eng"
    │   └── QDomElement  "year"
    │       └── QDomText  "2022"
    └── QDomElement  "book"  [attr: id="2"]
        ├── QDomElement  "title"
        │   └── QDomText  "C++ GUI Programming with Qt 4"
        ├── QDomElement  "author"
        │   └── QDomText  "Blanchette & Summerfield"
        └── QDomElement  "year"
            └── QDomText  "2008"
```

### Reading with QDomDocument

```cpp
#include <QDomDocument>
#include <QFile>
#include <QDebug>

QList<Book> loadBooksDOM(const QString &filePath)
{
    QList<Book> books;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return books;

    QDomDocument doc;
    QString errorMsg;
    int errorLine, errorCol;
    if (!doc.setContent(&file, &errorMsg, &errorLine, &errorCol)) {
        qWarning() << "DOM parse error at" << errorLine << ":" << errorCol
                   << "-" << errorMsg;
        file.close();
        return books;
    }
    file.close();

    QDomElement root = doc.documentElement();   // <library>
    QDomNodeList bookNodes = root.elementsByTagName("book");

    for (int i = 0; i < bookNodes.count(); ++i) {
        QDomElement elem = bookNodes.at(i).toElement();
        if (elem.isNull()) continue;

        Book book;
        book.id     = elem.attribute("id");
        book.title  = elem.firstChildElement("title").text();
        book.author = elem.firstChildElement("author").text();
        book.year   = elem.firstChildElement("year").text().toInt();
        books.append(book);
    }

    return books;
}
```

### Writing / Modifying with QDomDocument

```cpp
// Create a new DOM document programmatically
QDomDocument doc("LibraryML");

QDomElement root = doc.createElement("library");
doc.appendChild(root);

// Add a processing instruction
QDomProcessingInstruction pi =
    doc.createProcessingInstruction("xml", "version=\"1.0\" encoding=\"UTF-8\"");
doc.insertBefore(pi, root);

// Helper lambda to build a <book> node
auto makeBookNode = [&](const Book &book) {
    QDomElement bookElem = doc.createElement("book");
    bookElem.setAttribute("id", book.id);

    auto addChild = [&](const QString &tag, const QString &text) {
        QDomElement e = doc.createElement(tag);
        e.appendChild(doc.createTextNode(text));
        bookElem.appendChild(e);
    };

    addChild("title",  book.title);
    addChild("author", book.author);
    addChild("year",   QString::number(book.year));

    return bookElem;
};

for (const Book &book : books)
    root.appendChild(makeBookNode(book));

// Serialize to string with 4-space indentation
QFile out("output_dom.xml");
out.open(QIODevice::WriteOnly);
QTextStream stream(&out);
doc.save(stream, 4);   // indent = 4 spaces
out.close();
```

### In-Place Modification with DOM

```cpp
// Change a specific book's year in-place
void updateYear(QDomDocument &doc, const QString &bookId, int newYear)
{
    QDomNodeList books = doc.elementsByTagName("book");
    for (int i = 0; i < books.count(); ++i) {
        QDomElement book = books.at(i).toElement();
        if (book.attribute("id") == bookId) {
            QDomElement yearElem = book.firstChildElement("year");
            if (!yearElem.isNull()) {
                // Replace the text node
                QDomText textNode = yearElem.firstChild().toText();
                if (!textNode.isNull())
                    textNode.setData(QString::number(newYear));
            }
            return;
        }
    }
}

// Remove a <book> by id
void removeBook(QDomDocument &doc, const QString &bookId)
{
    QDomNodeList books = doc.elementsByTagName("book");
    for (int i = 0; i < books.count(); ++i) {
        QDomElement book = books.at(i).toElement();
        if (book.attribute("id") == bookId) {
            book.parentNode().removeChild(book);
            return;
        }
    }
}
```

---

## Comparing Approaches

```
Feature                 QXmlStreamReader/Writer    QDomDocument
─────────────────────── ────────────────────────── ────────────────────────
Memory usage            O(1) – streaming           O(n) – whole tree in RAM
Speed (large files)     Fast                       Slower (parse + allocate)
Random access           No (forward-only)          Yes (full tree)
In-place editing        No                         Yes
Ease of use             Moderate (manual state)    High (tree navigation)
Namespace support       Yes                        Yes
Write support           Yes (QXmlStreamWriter)     Yes (doc.save())
Thread safety           Read-only safe per thread  Read-only safe per thread
Best for                Large files, streaming,    Config files, small docs,
                        network feeds, SAX tasks   XPath-style queries, edit
```

---

## Advanced Topics

### Error Handling and Validation

```cpp
// Structured error handling pattern
class SafeXmlReader
{
public:
    struct ParseResult {
        bool        ok      = false;
        QString     error;
        int         line    = 0;
        int         column  = 0;
    };

    ParseResult parse(QIODevice *device, QList<Book> &books)
    {
        ParseResult result;
        QXmlStreamReader xml(device);
        xml.setNamespaceProcessing(true);

        try {
            while (!xml.atEnd()) {
                if (xml.hasError()) break;
                if (xml.readNextStartElement() && xml.name() == u"book") {
                    books.append(parseBook(xml));
                }
            }
        } catch (const std::exception &ex) {
            result.error  = ex.what();
            result.line   = xml.lineNumber();
            result.column = xml.columnNumber();
            return result;
        }

        if (xml.hasError()) {
            result.error  = xml.errorString();
            result.line   = xml.lineNumber();
            result.column = xml.columnNumber();
            return result;
        }

        result.ok = true;
        return result;
    }
    // ...
};
```

### Incremental / Chunked Parsing (Network Streams)

```cpp
// Feed data incrementally as it arrives from the network
class IncrementalParser : public QObject
{
    Q_OBJECT
public slots:
    void onReadyRead()
    {
        // Append new data to the reader buffer
        m_xml.addData(m_reply->readAll());

        while (!m_xml.atEnd()) {
            if (m_xml.readNextStartElement()) {
                if (m_xml.name() == u"item")
                    processItem(m_xml);
                else
                    m_xml.skipCurrentElement();
            }
        }

        // hasError() but not PrematureEndOfDocumentError is a real error
        if (m_xml.hasError() &&
            m_xml.error() != QXmlStreamReader::PrematureEndOfDocumentError) {
            qWarning() << "Stream error:" << m_xml.errorString();
        }
    }

private:
    QXmlStreamReader m_xml;
    QNetworkReply   *m_reply = nullptr;
    // ...
};
```

### Writing Large Files Efficiently

```cpp
// Stream directly to a compressed file using QIODevice chaining
#include <QtCore/QSaveFile>

void writeCompressedXml(const QString &path, const QList<Book> &books)
{
    // QSaveFile: atomic write (temp file → rename on commit)
    QSaveFile file(path);
    file.open(QIODevice::WriteOnly);

    QXmlStreamWriter xml(&file);
    xml.setAutoFormatting(false);   // disable pretty-print for smaller output
    xml.writeStartDocument();
    xml.writeStartElement("library");

    for (const Book &book : books) {
        xml.writeStartElement("book");
        xml.writeAttribute("id", book.id);
        xml.writeTextElement("title",  book.title);
        xml.writeTextElement("author", book.author);
        xml.writeTextElement("year",   QString::number(book.year));
        xml.writeEndElement();
    }

    xml.writeEndElement();
    xml.writeEndDocument();

    file.commit();   // atomic rename; nothing written on error
}
```

### State Machine Pattern for Complex Documents

```cpp
/*
 * State machine for parsing a complex XML like:
 *
 *  <catalog>
 *    <section name="fiction">
 *      <book> ... </book>
 *    </section>
 *    <section name="tech">
 *      <book> ... </book>
 *    </section>
 *  </catalog>
 *
 * State diagram:
 *
 *  [Start] ──► [InCatalog] ──► [InSection] ──► [InBook]
 *                  │                │               │
 *                  │          </section>        </book>
 *                  │               │               │
 *              </catalog>     [InCatalog] ◄──── [InSection]
 *                  │
 *               [Done]
 */
enum class ParseState { Start, InCatalog, InSection, InBook, Done };

void parseCatalog(QXmlStreamReader &xml)
{
    ParseState state = ParseState::Start;
    QString currentSection;
    Book    currentBook;

    while (!xml.atEnd()) {
        xml.readNext();

        if (xml.isStartElement()) {
            const auto name = xml.name();

            if (name == u"catalog") {
                state = ParseState::InCatalog;
            } else if (name == u"section" && state == ParseState::InCatalog) {
                currentSection = xml.attributes().value(u"name").toString();
                state = ParseState::InSection;
            } else if (name == u"book" && state == ParseState::InSection) {
                currentBook = Book{};
                currentBook.id = xml.attributes().value(u"id").toString();
                state = ParseState::InBook;
            } else if (state == ParseState::InBook) {
                if (name == u"title")  currentBook.title  = xml.readElementText();
                if (name == u"author") currentBook.author = xml.readElementText();
                if (name == u"year")   currentBook.year   = xml.readElementText().toInt();
            }
        }

        if (xml.isEndElement()) {
            const auto name = xml.name();
            if      (name == u"catalog") state = ParseState::Done;
            else if (name == u"section") state = ParseState::InCatalog;
            else if (name == u"book") {
                qDebug() << "[" << currentSection << "]" << currentBook.title;
                state = ParseState::InSection;
            }
        }
    }
}
```

### Attribute Iteration

```cpp
xml.readNextStartElement();
const QXmlStreamAttributes attrs = xml.attributes();

// Iterate all attributes
for (const QXmlStreamAttribute &attr : attrs) {
    qDebug() << attr.name()         // local name
             << attr.value()        // value as QStringView
             << attr.namespaceUri();// namespace URI (if any)
}

// Presence check & default value
QString lang = attrs.hasAttribute("lang")
             ? attrs.value("lang").toString()
             : QStringLiteral("en");

// Namespace-qualified lookup
QString href = attrs.value("http://www.w3.org/1999/xlink", "href").toString();
```

---

## Full Working Example – main.cpp

```cpp
// main.cpp – demonstrates read → modify → write round-trip
#include <QCoreApplication>
#include <QFile>
#include <QDebug>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include "book.h"
#include "xmlreader.h"
#include "xmlwriter.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ── 1. Write sample XML ──────────────────────────────────────────
    QList<Book> books = {
        { "1", "Qt 6 C++ GUI Programming Cookbook", "Lee Zhi Eng",           2022 },
        { "2", "C++ GUI Programming with Qt 4",     "Blanchette & Summerfield", 2008 },
        { "3", "An Introduction to Design Patterns", "Shalloway & Trott",     2004 },
    };

    XmlWriter writer;
    if (!writer.save("library.xml", books)) {
        qCritical() << "Failed to write XML";
        return 1;
    }
    qDebug() << "Written: library.xml";

    // ── 2. Read it back ──────────────────────────────────────────────
    XmlReader reader;
    QList<Book> loaded;
    if (!reader.load("library.xml", loaded)) {
        qCritical() << "Failed to read XML";
        return 1;
    }

    qDebug() << "Loaded" << loaded.size() << "books:";
    for (const Book &b : loaded)
        qDebug() << " " << b.id << b.title << b.year;

    // ── 3. Print as XML string ───────────────────────────────────────
    QString xmlString = writer.toXmlString(loaded);
    qDebug() << "\n--- XML String ---\n" << qPrintable(xmlString);

    return 0;
}
```

---

## Summary

```
┌─────────────────────────────────────────────────────────────────────┐
│                    Qt XML – Key Takeaways                           │
├─────────────────────────┬───────────────────────────────────────────┤
│ QXmlStreamReader        │                                           │
│  • Pull-based parsing   │  Use readNext() in a while loop           │
│  • Low memory (O(1))    │  Switch on tokenType()                    │
│  • Forward-only         │  readElementText() for leaf values        │
│  • Best for large XML   │  skipCurrentElement() to skip subtrees    │
│  • Handles namespaces   │  addData() for incremental/chunked feeds  │
├─────────────────────────┼───────────────────────────────────────────┤
│ QXmlStreamWriter        │                                           │
│  • Streaming output     │  writeStartElement() / writeEndElement()  │
│  • Auto-escaping        │  setAutoFormatting(true) for readability  │
│  • Low memory (O(1))    │  writeAttribute() before first char/child │
│  • writeAttributes()    │  writeCDATA() for raw data blocks         │
│    copies all attrs     │  writeEmptyElement() for <br/> style      │
├─────────────────────────┼───────────────────────────────────────────┤
│ QDomDocument            │                                           │
│  • Full DOM tree        │  doc.setContent() to parse                │
│  • Random access        │  elementsByTagName() to search            │
│  • In-place editing     │  setAttribute() / removeChild() to edit   │
│  • High memory (O(n))   │  doc.save(stream, indent) to serialize    │
│  • Best for small XML   │  firstChildElement() for navigation       │
├─────────────────────────┴───────────────────────────────────────────┤
│ Common Pitfalls                                                     │
│  ✗ Forgetting xml.hasError() check after the loop                   │
│  ✗ Not calling writeEndElement() for every writeStartElement()      │
│  ✗ Using QDomDocument for 100MB log files (RAM exhaustion)          │
│  ✗ Ignoring PrematureEndOfDocumentError in incremental feeds        │
│  ✗ Manually escaping & < > " in writeCharacters() (Qt does it)      │
├─────────────────────────────────────────────────────────────────────┤
│ Best Practices                                                      │
│  ✓ Prefer QXmlStreamReader for anything over a few hundred KB       │
│  ✓ Use QSaveFile for atomic XML writes                              │
│  ✓ Use skipCurrentElement() in fall-through cases                   │
│  ✓ Use readNextStartElement() for concise depth-first traversal     │
│  ✓ Always check xml.hasError() && not PrematureEndOfDocument        │
│  ✓ setAutoFormatting(true) during development; disable for prod     │
└─────────────────────────────────────────────────────────────────────┘
```

### Quick API Cheat-Sheet

```cpp
// ── Reader ─────────────────────────────────────────────────────────
QXmlStreamReader xml(device_or_bytearray);
xml.readNext();                         // advance one token
xml.atEnd()                             // loop condition
xml.hasError()                          // after loop
xml.tokenType()                         // current token enum
xml.isStartElement()                    // convenience bool
xml.isEndElement()
xml.name()                              // QStringView – element name
xml.attributes()                        // QXmlStreamAttributes
xml.attributes().value("attr")          // QStringView attribute value
xml.readElementText()                   // read text content + advance
xml.skipCurrentElement()                // skip subtree
xml.readNextStartElement()              // skip to next open tag
xml.lineNumber() / xml.columnNumber()   // for error messages
xml.errorString()                       // human-readable error

// ── Writer ─────────────────────────────────────────────────────────
QXmlStreamWriter xml(device_or_string_ptr);
xml.setAutoFormatting(true);
xml.setAutoFormattingIndent(4);
xml.writeStartDocument();
xml.writeStartDocument("1.0");
xml.writeEndDocument();
xml.writeStartElement("name");
xml.writeStartElement("nsUri", "name");
xml.writeEndElement();
xml.writeEmptyElement("name");
xml.writeAttribute("name", "value");
xml.writeAttributes(reader.attributes());  // copy from reader
xml.writeTextElement("name", "text");      // shorthand start+chars+end
xml.writeCharacters("text");               // auto-escaped
xml.writeCDATA("raw text");
xml.writeComment("comment");
xml.writeProcessingInstruction("target", "data");
xml.writeNamespace("uri", "prefix");
xml.hasError()
```

---

*Qt version referenced: Qt 6.x — APIs are backward-compatible with Qt 5.x except for `QStringView` usage in `name()` (Qt 6 returns `QStringView`; Qt 5 returns `QStringRef`).*