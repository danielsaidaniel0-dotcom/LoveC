#include "llvm/Support/JSON.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/raw_ostream.h"

#include "lexer.hpp"
#include "parser.hpp"
#include "semantic.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <vector>
#include <unordered_map>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

constexpr std::size_t MAX_MESSAGE_SIZE = 16 * 1024 * 1024;

struct Document {
    std::string text;
    int64_t version;
};

using DocumentStore = std::unordered_map<std::string, Document>;

void sendMessage(llvm::json::Value message) {
    std::string payload;
    llvm::raw_string_ostream stream(payload);
    stream << message;
    stream.flush();

    std::cout << "Content-Length: " << payload.size() << "\r\n\r\n";
    std::cout.write(payload.data(),
                    static_cast<std::streamsize>(payload.size()));
    std::cout.flush();
}

void sendError(const llvm::json::Value *id,
               int code,
               const std::string &message) {
    llvm::json::Object error;
    error["code"] = code;
    error["message"] = message;

    llvm::json::Object response;
    response["jsonrpc"] = "2.0";
    response["id"] = id ? *id : llvm::json::Value(nullptr);
    response["error"] = std::move(error);

    sendMessage(std::move(response));
}

void sendResult(const llvm::json::Value &id,
                llvm::json::Value result) {
    llvm::json::Object response;
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = std::move(result);

    sendMessage(std::move(response));
}

bool readMessage(std::string &body) {
    std::optional<std::size_t> contentLength;
    std::string line;

    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();

        if (line.empty())
            break;

        const std::size_t separator = line.find(':');
        if (separator == std::string::npos)
            continue;

        std::string name = line.substr(0, separator);
        for (char &character : name) {
            character = static_cast<char>(
                std::tolower(static_cast<unsigned char>(character)));
        }

        if (name == "content-length") {
            const std::string value = line.substr(separator + 1);

            try {
                std::size_t parsedLength = 0;
                const unsigned long long parsed =
                    std::stoull(value, &parsedLength);

                const std::size_t lastNonSpace =
                    value.find_last_not_of(" \t");

                if (lastNonSpace == std::string::npos ||
                    parsedLength != lastNonSpace + 1 ||
                    parsed > MAX_MESSAGE_SIZE) {
                    return false;
                }

                contentLength = static_cast<std::size_t>(parsed);
            } catch (...) {
                return false;
            }
        }
    }

    if (!contentLength)
        return false;

    body.assign(*contentLength, '\0');
    std::cin.read(body.data(),
                  static_cast<std::streamsize>(*contentLength));

    return static_cast<std::size_t>(std::cin.gcount()) == *contentLength;
}

llvm::json::Value makeInitializeResult() {
    llvm::json::Object syncOptions;
    syncOptions["openClose"] = true;

    // TextDocumentSyncKind::Full
    syncOptions["change"] = 1;

    llvm::json::Object saveOptions;
    saveOptions["includeText"] = true;
    syncOptions["save"] = std::move(saveOptions);

    llvm::json::Object capabilities;
    capabilities["textDocumentSync"] = std::move(syncOptions);

    llvm::json::Object completionOptions;
    completionOptions["resolveProvider"] = false;
    capabilities["completionProvider"] = std::move(completionOptions);
    capabilities["definitionProvider"] = true;
    capabilities["hoverProvider"] = true;
    capabilities["documentSymbolProvider"] = true;
    capabilities["documentFormattingProvider"] = true;

    llvm::json::Object serverInfo;
    serverInfo["name"] = "LoveC Language Server";
    serverInfo["version"] = "0.2.0";

    llvm::json::Object result;
    result["capabilities"] = std::move(capabilities);
    result["serverInfo"] = std::move(serverInfo);

    return llvm::json::Value(std::move(result));
}


bool parseDiagnosticLocation(
    const std::string &message,
    int &line,
    int &column,
    std::string &description
) {
    const std::size_t lineMarker = message.find("line ");
    if (lineMarker == std::string::npos)
        return false;

    const std::size_t lineStart = lineMarker + 5;
    const std::size_t comma = message.find(',', lineStart);
    if (comma == std::string::npos)
        return false;

    const std::size_t columnMarker = message.find("column ", comma);
    if (columnMarker == std::string::npos)
        return false;

    const std::size_t columnStart = columnMarker + 7;
    const std::size_t colon = message.find(':', columnStart);
    if (colon == std::string::npos)
        return false;

    try {
        line = std::stoi(message.substr(lineStart, comma - lineStart));
        column = std::stoi(
            message.substr(columnStart, colon - columnStart)
        );
    } catch (...) {
        return false;
    }

    description = colon + 1 < message.size()
        ? message.substr(colon + 1)
        : message;

    if (!description.empty() && description.front() == ' ')
        description.erase(0, 1);

    return true;
}

llvm::json::Object makeDiagnostic(
    int line,
    int column,
    const std::string &message
) {
    // LoveC frontend locations are 1-based; LSP positions are 0-based.
    const int startLine = line > 0 ? line - 1 : 0;
    const int startColumn = column > 0 ? column - 1 : 0;

    llvm::json::Object start;
    start["line"] = startLine;
    start["character"] = startColumn;

    llvm::json::Object end;
    end["line"] = startLine;
    end["character"] = startColumn + 1;

    llvm::json::Object range;
    range["start"] = std::move(start);
    range["end"] = std::move(end);

    llvm::json::Object diagnostic;
    diagnostic["range"] = std::move(range);
    diagnostic["severity"] = 1; // Error
    diagnostic["source"] = "LoveC";
    diagnostic["message"] = message;

    return diagnostic;
}

void appendDiagnostic(
    llvm::json::Array &diagnostics,
    const std::string &message
) {
    int line = 1;
    int column = 1;
    std::string description;

    if (!parseDiagnosticLocation(
            message, line, column, description)) {
        line = 1;
        column = 1;
        description = message;
    }

    diagnostics.push_back(
        makeDiagnostic(line, column, description)
    );
}

llvm::json::Array analyzeDocument(const std::string &source) {
    llvm::json::Array diagnostics;
    std::vector<lovec1::Token> tokens;

    // Lexer errors currently throw and stop tokenization.
    try {
        lovec1::Lexer lexer(source);
        tokens = lexer.tokenize();
    } catch (const std::exception &error) {
        appendDiagnostic(diagnostics, error.what());
        return diagnostics;
    }

    // Parser errors currently throw and stop parsing.
    lovec1::Node program;
    try {
        lovec1::Parser parser(std::move(tokens));
        program = parser.parse();
    } catch (const std::exception &error) {
        appendDiagnostic(diagnostics, error.what());
        return diagnostics;
    }

    // Semantic analysis can report multiple errors.
    lovec1::SemanticAnalyzer analyzer;
    analyzer.analyze(program);

    for (const std::string &error : analyzer.errors())
        appendDiagnostic(diagnostics, error);

    return diagnostics;
}

void publishDiagnostics(
    const std::string &uri,
    llvm::json::Array diagnostics
) {
    llvm::json::Object params;
    params["uri"] = uri;
    params["diagnostics"] = std::move(diagnostics);

    llvm::json::Object notification;
    notification["jsonrpc"] = "2.0";
    notification["method"] = "textDocument/publishDiagnostics";
    notification["params"] = std::move(params);

    sendMessage(std::move(notification));
}

void publishCurrentDiagnostics(
    const llvm::json::Object &params,
    const DocumentStore &documents
) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    if (!textDocument)
        return;

    auto uri = textDocument->getString("uri");
    if (!uri)
        return;

    auto document = documents.find(uri->str());
    if (document == documents.end())
        return;

    publishDiagnostics(
        uri->str(),
        analyzeDocument(document->second.text)
    );
}

void handleDidOpen(const llvm::json::Object &params,
                   DocumentStore &documents) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    if (!textDocument)
        return;

    auto uri = textDocument->getString("uri");
    auto text = textDocument->getString("text");
    auto version = textDocument->getInteger("version");

    if (!uri || !text || !version)
        return;

    documents[uri->str()] = Document{
        text->str(),
        *version
    };
}

void handleDidChange(const llvm::json::Object &params,
                     DocumentStore &documents) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    const llvm::json::Array *contentChanges =
        params.getArray("contentChanges");

    if (!textDocument || !contentChanges)
        return;

    auto uri = textDocument->getString("uri");
    auto version = textDocument->getInteger("version");

    if (!uri || !version)
        return;

    auto document = documents.find(uri->str());

    if (document == documents.end())
        return;

    // Ignore outdated document versions.
    if (*version <= document->second.version)
        return;

    // Full synchronization: each change contains the complete document.
    for (const llvm::json::Value &change : *contentChanges) {
        const llvm::json::Object *changeObject =
            change.getAsObject();

        if (!changeObject)
            continue;

        auto text = changeObject->getString("text");

        if (text)
            document->second.text = text->str();
    }

    document->second.version = *version;
}

void handleDidSave(const llvm::json::Object &params,
                   DocumentStore &documents) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    if (!textDocument)
        return;

    auto uri = textDocument->getString("uri");

    if (!uri)
        return;

    auto document = documents.find(uri->str());

    if (document == documents.end())
        return;

    // The save notification may include the current full document text.
    auto savedText = params.getString("text");

    if (savedText)
        document->second.text = savedText->str();
}

void handleDidClose(const llvm::json::Object &params,
                    DocumentStore &documents) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    if (!textDocument)
        return;

    auto uri = textDocument->getString("uri");

    if (uri)
        documents.erase(uri->str());
}


llvm::json::Object makeCompletionItem(
    const std::string &label,
    int kind,
    const std::string &detail,
    const std::string &insertText
) {
    llvm::json::Object item;
    item["label"] = label;
    item["kind"] = kind;
    item["detail"] = detail;
    item["insertText"] = insertText;
    return item;
}

void addCompletion(
    llvm::json::Array &items,
    const std::string &label,
    int kind,
    const std::string &detail,
    const std::string &insertText = ""
) {
    items.push_back(makeCompletionItem(
        label,
        kind,
        detail,
        insertText.empty() ? label : insertText
    ));
}

llvm::json::Array makeCompletions(const std::string &source) {
    llvm::json::Array items;

    // LoveC keywords (CompletionItemKind: Keyword = 14).
    const std::vector<std::string> keywords = {
        "love_fn",
        "love_use",
        "love_say",
        "love_read",
        "love_return",
        "love_while",
        "love_for",
        "love_break",
        "love_continue",
        "otherwise",
        "end",
        "in",
        "true",
        "false"
    };

    for (const std::string &keyword : keywords) {
        addCompletion(
            items,
            keyword,
            14,
            "LoveC keyword"
        );
    }

    // Built-in callable functions (CompletionItemKind: Function = 3).
    addCompletion(
        items,
        "love_count",
        3,
        "Built-in function: love_count(array) -> int"
    );

    addCompletion(
        items,
        "love_random",
        3,
        "Built-in function: love_random(min: int, max: int) -> int"
    );

    // Built-in statements.
    addCompletion(
        items,
        "love_say",
        14,
        "Output statement"
    );

    addCompletion(
        items,
        "love_read",
        14,
        "Input statement"
    );

    // Primitive and supported array types.
    const std::vector<std::string> types = {
        "int",
        "float",
        "bool",
        "string",
        "array<int>",
        "array<float>",
        "array<bool>",
        "array<string>"
    };

    for (const std::string &type : types) {
        addCompletion(
            items,
            type,
            25,
            "LoveC type"
        );
    }

    // Parse the current document to discover user-defined functions.
    // Incomplete source is normal while editing, so parsing failure
    // does not prevent the static suggestions above.
    try {
        lovec1::Lexer lexer(source);
        auto tokens = lexer.tokenize();

        lovec1::Parser parser(std::move(tokens));
        lovec1::Node program = parser.parse();

        for (const lovec1::Node &node : program.children) {
            if (node.type != lovec1::NodeType::Function)
                continue;

            if (node.name == "main")
                continue;

            std::string signature = node.name + "(";

            for (std::size_t i = 0; i < node.parameters.size(); ++i) {
                if (i != 0)
                    signature += ", ";

                signature += node.parameters[i].first;
                signature += ": ";
                signature += node.parameters[i].second;
            }

            signature += ") -> ";
            signature += node.returnType;

            addCompletion(
                items,
                node.name,
                3,
                "User function: " + signature
            );
        }
    } catch (const std::exception &) {
        // The document may be syntactically incomplete while typing.
    }

    return items;
}

llvm::json::Array getDocumentCompletions(
    const llvm::json::Object &params,
    const DocumentStore &documents
) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    if (!textDocument)
        return makeCompletions("");

    auto uri = textDocument->getString("uri");

    if (!uri)
        return makeCompletions("");

    auto document = documents.find(uri->str());

    if (document == documents.end())
        return makeCompletions("");

    return makeCompletions(document->second.text);
}


std::optional<std::string> findCallAtPosition(
    const lovec1::Node &node,
    int line,
    int character
) {
    if (node.type == lovec1::NodeType::Call &&
        node.line - 1 == line) {
        const int start = node.column - 1;
        const int end = start + static_cast<int>(node.name.size());

        if (character >= start && character < end)
            return node.name;
    }

    for (const lovec1::Node &child : node.children) {
        auto result = findCallAtPosition(child, line, character);

        if (result)
            return result;
    }

    return std::nullopt;
}

std::optional<std::string> findFunctionCall(
    const std::string &source,
    int line,
    int character
) {
    try {
        lovec1::Lexer lexer(source);
        auto tokens = lexer.tokenize();

        lovec1::Parser parser(std::move(tokens));
        lovec1::Node program = parser.parse();

        return findCallAtPosition(program, line, character);
    } catch (const std::exception &) {
        return std::nullopt;
    }
}


const lovec1::Node *findCallNodeAtPosition(
    const lovec1::Node &node,
    int line,
    int character
) {
    if (node.type == lovec1::NodeType::Call &&
        node.line - 1 == line) {
        const int start = node.column - 1;
        const int end = start + static_cast<int>(node.name.size());

        if (character >= start && character < end)
            return &node;
    }

    for (const lovec1::Node &child : node.children) {
        const lovec1::Node *result =
            findCallNodeAtPosition(child, line, character);

        if (result)
            return result;
    }

    return nullptr;
}

llvm::json::Value makeHover(
    const std::string &source,
    int line,
    int character
) {
    try {
        lovec1::Lexer lexer(source);
        auto tokens = lexer.tokenize();

        lovec1::Parser parser(std::move(tokens));
        lovec1::Node program = parser.parse();

        const lovec1::Node *call =
            findCallNodeAtPosition(program, line, character);

        if (!call)
            return nullptr;

        const std::string &name = call->name;
        std::string markdown;

        if (name == "love_count") {
            markdown =
                "### `love_count(array)` → `int`\n\n"
                "**LoveC built-in function**\n\n"
                "Returns the number of elements in an array.";
        }
        else if (name == "love_random") {
            markdown =
                "### `love_random(min: int, max: int)` → `int`\n\n"
                "**LoveC built-in function**\n\n"
                "Returns a random integer within the supplied range.";
        }
        else {
            const lovec1::Node *function = nullptr;

            for (const lovec1::Node &node : program.children) {
                if (node.type == lovec1::NodeType::Function &&
                    node.name == name) {
                    function = &node;
                    break;
                }
            }

            if (!function)
                return nullptr;

            std::string signature = function->name + "(";

            for (std::size_t i = 0;
                 i < function->parameters.size();
                 ++i) {
                if (i != 0)
                    signature += ", ";

                signature += function->parameters[i].first;
                signature += ": ";
                signature += function->parameters[i].second;
            }

            signature += ") -> ";
            signature += function->returnType;

            markdown =
                "### `" + signature + "`\n\n"
                "**User-defined function**";
        }

        llvm::json::Object start;
        start["line"] = line;
        start["character"] = call->column - 1;

        llvm::json::Object end;
        end["line"] = line;
        end["character"] =
            call->column - 1 + static_cast<int>(name.size());

        llvm::json::Object range;
        range["start"] = std::move(start);
        range["end"] = std::move(end);

        llvm::json::Object contents;
        contents["kind"] = "markdown";
        contents["value"] = markdown;

        llvm::json::Object hover;
        hover["contents"] = std::move(contents);
        hover["range"] = std::move(range);

        return llvm::json::Value(std::move(hover));

    } catch (const std::exception &) {
        // Incomplete source cannot provide reliable hover information.
    }

    return nullptr;
}

llvm::json::Value getHover(
    const llvm::json::Object &params,
    const DocumentStore &documents
) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    const llvm::json::Object *position =
        params.getObject("position");

    if (!textDocument || !position)
        return nullptr;

    auto uri = textDocument->getString("uri");
    auto line = position->getInteger("line");
    auto character = position->getInteger("character");

    if (!uri || !line || !character ||
        *line < 0 || *character < 0) {
        return nullptr;
    }

    auto document = documents.find(uri->str());

    if (document == documents.end())
        return nullptr;

    return makeHover(
        document->second.text,
        static_cast<int>(*line),
        static_cast<int>(*character)
    );
}

llvm::json::Value makeDefinitionLocation(
    const std::string &source,
    const std::string &uri,
    const std::string &functionName
) {
    try {
        lovec1::Lexer lexer(source);
        auto tokens = lexer.tokenize();

        lovec1::Parser parser(std::move(tokens));
        lovec1::Node program = parser.parse();

        for (const lovec1::Node &node : program.children) {
            if (node.type != lovec1::NodeType::Function ||
                node.name != functionName) {
                continue;
            }

            // Function nodes inherit the location of the "love_fn"
            // statement. Find the actual function name on that line.
            std::size_t lineStart = 0;

            for (int currentLine = 1;
                 currentLine < node.line;
                 ++currentLine) {
                lineStart = source.find('\n', lineStart);

                if (lineStart == std::string::npos)
                    return nullptr;

                ++lineStart;
            }

            std::size_t lineEnd = source.find('\n', lineStart);

            if (lineEnd == std::string::npos)
                lineEnd = source.size();

            const std::string lineText =
                source.substr(lineStart, lineEnd - lineStart);

            const std::size_t statementOffset =
                node.column > 0
                    ? static_cast<std::size_t>(node.column - 1)
                    : 0;

            if (statementOffset >= lineText.size())
                return nullptr;

            const std::size_t keyword =
                lineText.find("love_fn", statementOffset);

            if (keyword == std::string::npos)
                return nullptr;

            std::size_t nameStart = keyword + 7;

            while (nameStart < lineText.size() &&
                   std::isspace(
                       static_cast<unsigned char>(lineText[nameStart]))) {
                ++nameStart;
            }

            if (lineText.compare(
                    nameStart,
                    functionName.size(),
                    functionName) != 0) {
                return nullptr;
            }

            const int startCharacter =
                static_cast<int>(nameStart);

            llvm::json::Object start;
            start["line"] = node.line - 1;
            start["character"] = startCharacter;

            llvm::json::Object end;
            end["line"] = node.line - 1;
            end["character"] =
                startCharacter + static_cast<int>(functionName.size());

            llvm::json::Object range;
            range["start"] = std::move(start);
            range["end"] = std::move(end);

            llvm::json::Object location;
            location["uri"] = uri;
            location["range"] = std::move(range);

            return llvm::json::Value(std::move(location));
        }
    } catch (const std::exception &) {
        // Invalid or incomplete source cannot provide a definition.
    }

    return nullptr;
}

llvm::json::Value getDefinition(
    const llvm::json::Object &params,
    const DocumentStore &documents
) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    const llvm::json::Object *position =
        params.getObject("position");

    if (!textDocument || !position)
        return nullptr;

    auto uri = textDocument->getString("uri");
    auto line = position->getInteger("line");
    auto character = position->getInteger("character");

    if (!uri || !line || !character ||
        *line < 0 || *character < 0) {
        return nullptr;
    }

    auto document = documents.find(uri->str());

    if (document == documents.end())
        return nullptr;

    auto functionName = findFunctionCall(
        document->second.text,
        static_cast<int>(*line),
        static_cast<int>(*character)
    );

    if (!functionName)
        return nullptr;

    return makeDefinitionLocation(
        document->second.text,
        uri->str(),
        *functionName
    );
}


llvm::json::Object makePosition(int line, int character) {
    llvm::json::Object position;
    position["line"] = line;
    position["character"] = character;
    return position;
}

llvm::json::Object makeRange(
    int startLine,
    int startCharacter,
    int endLine,
    int endCharacter
) {
    llvm::json::Object range;
    range["start"] = makePosition(startLine, startCharacter);
    range["end"] = makePosition(endLine, endCharacter);
    return range;
}

llvm::json::Array makeDocumentSymbols(const std::string &source) {
    llvm::json::Array symbols;

    try {
        lovec1::Lexer lexer(source);
        auto tokens = lexer.tokenize();

        lovec1::Parser parser(std::move(tokens));
        lovec1::Node program = parser.parse();

        for (const lovec1::Node &node : program.children) {
            if (node.type != lovec1::NodeType::Function)
                continue;

            // Function node location points to "love_fn".
            // Find the actual function identifier on that line.
            std::size_t lineStart = 0;

            for (int currentLine = 1;
                 currentLine < node.line;
                 ++currentLine) {
                lineStart = source.find('\n', lineStart);

                if (lineStart == std::string::npos)
                    break;

                ++lineStart;
            }

            if (lineStart == std::string::npos)
                continue;

            std::size_t lineEnd = source.find('\n', lineStart);

            if (lineEnd == std::string::npos)
                lineEnd = source.size();

            const std::string lineText =
                source.substr(lineStart, lineEnd - lineStart);

            const std::size_t statementOffset =
                node.column > 0
                    ? static_cast<std::size_t>(node.column - 1)
                    : 0;

            const std::size_t keyword =
                lineText.find("love_fn", statementOffset);

            if (keyword == std::string::npos)
                continue;

            std::size_t nameStart = keyword + 7;

            while (nameStart < lineText.size() &&
                   std::isspace(
                       static_cast<unsigned char>(lineText[nameStart]))) {
                ++nameStart;
            }

            if (lineText.compare(
                    nameStart,
                    node.name.size(),
                    node.name) != 0) {
                continue;
            }

            const int startCharacter =
                static_cast<int>(nameStart);

            const int endCharacter =
                startCharacter + static_cast<int>(node.name.size());

            // Include the complete function declaration through "end".
            int endLine = node.line - 1;
            int endLineCharacter = static_cast<int>(lineText.size());

            std::size_t searchPosition = lineEnd;

            while (searchPosition < source.size()) {
                if (source[searchPosition] == '\n') {
                    ++endLine;
                    searchPosition++;

                    std::size_t nextLineEnd =
                        source.find('\n', searchPosition);

                    if (nextLineEnd == std::string::npos)
                        nextLineEnd = source.size();

                    const std::string currentLine = source.substr(
                        searchPosition,
                        nextLineEnd - searchPosition
                    );

                    endLineCharacter =
                        static_cast<int>(currentLine.size());

                    if (currentLine.find("end") != std::string::npos) {
                        break;
                    }

                    searchPosition = nextLineEnd;
                } else {
                    ++searchPosition;
                }
            }

            std::string detail = "(";

            for (std::size_t i = 0; i < node.parameters.size(); ++i) {
                if (i != 0)
                    detail += ", ";

                detail += node.parameters[i].first;
                detail += ": ";
                detail += node.parameters[i].second;
            }

            detail += ") -> ";
            detail += node.returnType;

            llvm::json::Object symbol;
            symbol["name"] = node.name;
            symbol["detail"] = detail;

            // SymbolKind::Function = 12.
            symbol["kind"] = 12;

            symbol["range"] = makeRange(
                node.line - 1,
                static_cast<int>(statementOffset),
                endLine,
                endLineCharacter
            );

            symbol["selectionRange"] = makeRange(
                node.line - 1,
                startCharacter,
                node.line - 1,
                endCharacter
            );

            symbols.push_back(std::move(symbol));
        }
    } catch (const std::exception &) {
        // Do not return partial symbols from invalid source.
    }

    return symbols;
}

llvm::json::Array getDocumentSymbols(
    const llvm::json::Object &params,
    const DocumentStore &documents
) {
    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    if (!textDocument)
        return {};

    auto uri = textDocument->getString("uri");

    if (!uri)
        return {};

    auto document = documents.find(uri->str());

    if (document == documents.end())
        return {};

    return makeDocumentSymbols(document->second.text);
}


std::string formatLoveCDocument(
    const std::string &source,
    int tabSize,
    bool insertSpaces
) {
    // Validate the complete document before changing formatting.
    lovec1::Lexer lexer(source);
    auto tokens = lexer.tokenize();

    lovec1::Parser parser(tokens);
    parser.parse();

    if (source.empty())
        return source;

    tabSize = std::max(1, std::min(tabSize, 16));

    const std::string indentUnit =
        insertSpaces
            ? std::string(static_cast<std::size_t>(tabSize), ' ')
            : "\t";

    // Preserve the document's newline convention.
    const std::string newline =
        source.find("\r\n") != std::string::npos ? "\r\n" : "\n";

    std::vector<std::string> lines;
    std::size_t position = 0;

    while (position < source.size()) {
        std::size_t end = source.find('\n', position);

        if (end == std::string::npos) {
            lines.push_back(source.substr(position));
            position = source.size();
        } else {
            std::string line = source.substr(position, end - position);

            if (!line.empty() && line.back() == '\r')
                line.pop_back();

            lines.push_back(std::move(line));
            position = end + 1;
        }
    }

    const bool hasFinalNewline =
        !source.empty() && source.back() == '\n';

    // Find the first meaningful token on each source line.
    std::vector<std::optional<lovec1::TokenType>> firstTokens(
        lines.size()
    );

    for (const lovec1::Token &token : tokens) {
        if (token.type == lovec1::TokenType::Newline ||
            token.type == lovec1::TokenType::EndOfFile) {
            continue;
        }

        const std::size_t lineIndex =
            token.line > 0
                ? static_cast<std::size_t>(token.line - 1)
                : 0;

        if (lineIndex < firstTokens.size() &&
            !firstTokens[lineIndex]) {
            firstTokens[lineIndex] = token.type;
        }
    }

    std::string result;
    int indentation = 0;

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string &original = lines[i];

        std::size_t first = original.find_first_not_of(" \t");

        // Preserve blank lines.
        if (first == std::string::npos) {
            if (i + 1 < lines.size() || hasFinalNewline)
                result += newline;

            continue;
        }

        const std::string content = original.substr(first);

        bool closesBlock = false;
        bool opensBlock = false;

        if (firstTokens[i]) {
            using lovec1::TokenType;

            const TokenType type = *firstTokens[i];

            closesBlock =
                type == TokenType::End ||
                type == TokenType::Otherwise;

            opensBlock =
                type == TokenType::LoveFn ||
                type == TokenType::LoveWhile ||
                type == TokenType::LoveFor ||
                type == TokenType::Question ||
                type == TokenType::Otherwise;
        }

        if (closesBlock)
            indentation = std::max(0, indentation - 1);

        for (int level = 0; level < indentation; ++level)
            result += indentUnit;

        result += content;

        if (opensBlock)
            ++indentation;

        if (i + 1 < lines.size() || hasFinalNewline)
            result += newline;
    }

    return result;
}

llvm::json::Array getDocumentFormatting(
    const llvm::json::Object &params,
    const DocumentStore &documents
) {
    llvm::json::Array edits;

    const llvm::json::Object *textDocument =
        params.getObject("textDocument");

    if (!textDocument)
        return edits;

    auto uri = textDocument->getString("uri");

    if (!uri)
        return edits;

    auto document = documents.find(uri->str());

    if (document == documents.end())
        return edits;

    int tabSize = 4;
    bool insertSpaces = true;

    if (const llvm::json::Object *options =
            params.getObject("options")) {
        if (auto value = options->getInteger("tabSize"))
            tabSize = static_cast<int>(*value);

        if (auto value = options->getBoolean("insertSpaces"))
            insertSpaces = *value;
    }

    try {
        const std::string formatted = formatLoveCDocument(
            document->second.text,
            tabSize,
            insertSpaces
        );

        if (formatted == document->second.text)
            return edits;

        int endLine = 0;
        int endCharacter = 0;

        for (char character : document->second.text) {
            if (character == '\n') {
                ++endLine;
                endCharacter = 0;
            } else if (character != '\r') {
                ++endCharacter;
            }
        }

        llvm::json::Object edit;
        edit["range"] = makeRange(
            0, 0, endLine, endCharacter
        );
        edit["newText"] = formatted;

        edits.push_back(std::move(edit));
    } catch (const std::exception &) {
        // Invalid source must not receive a destructive formatting edit.
    }

    return edits;
}

int runServer() {
    bool shutdownRequested = false;
    DocumentStore documents;
    std::string body;

    while (readMessage(body)) {
        auto parsed = llvm::json::parse(body);

        if (!parsed) {
            llvm::consumeError(parsed.takeError());
            sendError(nullptr, -32700, "Parse error");
            continue;
        }

        llvm::json::Value message = std::move(*parsed);
        llvm::json::Object *request = message.getAsObject();

        if (!request) {
            sendError(nullptr, -32600, "Invalid Request");
            continue;
        }

        const llvm::json::Value *id = request->get("id");
        const auto method = request->getString("method");

        if (!method) {
            sendError(id, -32600, "Invalid Request");
            continue;
        }

        if (*method == "initialize") {
            if (id)
                sendResult(*id, makeInitializeResult());

            continue;
        }

        if (*method == "initialized")
            continue;

        if (*method == "shutdown") {
            shutdownRequested = true;

            if (id)
                sendResult(*id, nullptr);

            continue;
        }

        if (*method == "exit")
            return shutdownRequested ? 0 : 1;

        const llvm::json::Object *params =
            request->getObject("params");

        if (*method == "textDocument/completion") {
            llvm::json::Array items;

            if (params)
                items = getDocumentCompletions(*params, documents);
            else
                items = makeCompletions("");

            if (id)
                sendResult(*id, llvm::json::Value(std::move(items)));

            continue;
        }

        if (*method == "textDocument/hover") {
            if (id) {
                llvm::json::Value result =
                    params ? getHover(*params, documents)
                           : llvm::json::Value(nullptr);

                sendResult(*id, std::move(result));
            }

            continue;
        }

        if (*method == "textDocument/definition") {
            if (id) {
                llvm::json::Value result =
                    params ? getDefinition(*params, documents)
                           : llvm::json::Value(nullptr);

                sendResult(*id, std::move(result));
            }

            continue;
        }

        if (*method == "textDocument/documentSymbol") {
            llvm::json::Array symbols;

            if (params)
                symbols = getDocumentSymbols(*params, documents);

            if (id)
                sendResult(*id, llvm::json::Value(std::move(symbols)));

            continue;
        }

        if (*method == "textDocument/formatting") {
            llvm::json::Array edits;

            if (params)
                edits = getDocumentFormatting(*params, documents);

            if (id)
                sendResult(*id, llvm::json::Value(std::move(edits)));

            continue;
        }

        if (*method == "textDocument/didOpen") {
            if (params) {
                handleDidOpen(*params, documents);
                publishCurrentDiagnostics(*params, documents);
            }

            continue;
        }

        if (*method == "textDocument/didChange") {
            if (params) {
                handleDidChange(*params, documents);
                publishCurrentDiagnostics(*params, documents);
            }

            continue;
        }

        if (*method == "textDocument/didSave") {
            if (params) {
                handleDidSave(*params, documents);
                publishCurrentDiagnostics(*params, documents);
            }

            continue;
        }

        if (*method == "textDocument/didClose") {
            if (params) {
                const llvm::json::Object *textDocument =
                    params->getObject("textDocument");
                auto uri = textDocument
                    ? textDocument->getString("uri")
                    : std::optional<llvm::StringRef>();

                handleDidClose(*params, documents);

                if (uri)
                    publishDiagnostics(uri->str(), llvm::json::Array{});
            }

            continue;
        }

        // Notifications do not receive JSON-RPC responses.
        if (!id)
            continue;

        sendError(id, -32601, "Method not found");
    }

    return shutdownRequested ? 0 : 1;
}

} // namespace

int main() {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    return runServer();
}
