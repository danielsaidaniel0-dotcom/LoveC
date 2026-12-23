#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <stdexcept>
#include <cctype>
#include <filesystem>

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Support/FileSystem.h>

enum class TokenType {
    Identifier, Number,
    Plus, Minus, Star, Slash,
    LeftParen, RightParen,
    LeftBrace, RightBrace,
    Semicolon, Equal,
    EqualEqual, Bang, BangEqual,
    Less, LessEqual, Greater, GreaterEqual,
    LogicalAnd, LogicalOr,
    End
};

struct Token {
    TokenType type;
    std::string text;
    int line;
};

class Lexer {
    std::string source;
    size_t pos = 0;
    int line = 1;

public:
    explicit Lexer(const std::string& source) : source(source) {}

    std::vector<Token> tokenize() {
        std::vector<Token> result;

        while (pos < source.size()) {
            char c = source[pos];

            if (std::isspace(static_cast<unsigned char>(c))) {
                if (c == '\n') ++line;
                ++pos;
                continue;
            }

            if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
                size_t start = pos++;
                while (pos < source.size()) {
                    char n = source[pos];
                    if (!std::isalnum(static_cast<unsigned char>(n)) && n != '_')
                        break;
                    ++pos;
                }
                result.push_back({TokenType::Identifier,
                    source.substr(start, pos - start), line});
                continue;
            }

            if (std::isdigit(static_cast<unsigned char>(c))) {
                size_t start = pos++;
                while (pos < source.size() &&
                       std::isdigit(static_cast<unsigned char>(source[pos])))
                    ++pos;
                result.push_back({TokenType::Number,
                    source.substr(start, pos - start), line});
                continue;
            }

            if (pos + 1 < source.size()) {
                std::string pair = source.substr(pos, 2);
                TokenType pairType;
                bool matched = true;

                if (pair == "==") pairType = TokenType::EqualEqual;
                else if (pair == "!=") pairType = TokenType::BangEqual;
                else if (pair == "<=") pairType = TokenType::LessEqual;
                else if (pair == ">=") pairType = TokenType::GreaterEqual;
                else if (pair == "&&") pairType = TokenType::LogicalAnd;
                else if (pair == "||") pairType = TokenType::LogicalOr;
                else matched = false;

                if (matched) {
                    result.push_back({pairType, pair, line});
                    pos += 2;
                    continue;
                }
            }

            TokenType type;
            switch (c) {
                case '+': type = TokenType::Plus; break;
                case '-': type = TokenType::Minus; break;
                case '*': type = TokenType::Star; break;
                case '/': type = TokenType::Slash; break;
                case '(': type = TokenType::LeftParen; break;
                case ')': type = TokenType::RightParen; break;
                case '{': type = TokenType::LeftBrace; break;
                case '}': type = TokenType::RightBrace; break;
                case ';': type = TokenType::Semicolon; break;
                case '=': type = TokenType::Equal; break;
                case '!': type = TokenType::Bang; break;
                case '<': type = TokenType::Less; break;
                case '>': type = TokenType::Greater; break;
                default:
                    throw std::runtime_error(
                        "Unexpected character '" + std::string(1, c) +
                        "' on line " + std::to_string(line));
            }

            result.push_back({type, std::string(1, c), line});
            ++pos;
        }

        result.push_back({TokenType::End, "", line});
        return result;
    }
};

class Compiler {
    std::vector<Token> tokens;
    size_t pos = 0;

    llvm::LLVMContext context;
    llvm::Module module;
    llvm::IRBuilder<> builder;

    llvm::Function* mainFunction = nullptr;
    llvm::Function* printfFunction = nullptr;

    std::unordered_map<std::string, llvm::AllocaInst*> variables;

    const Token& current() const {
        return tokens.at(pos);
    }

    bool check(TokenType type) const {
        return current().type == type;
    }

    bool checkWord(const std::string& word) const {
        return check(TokenType::Identifier) && current().text == word;
    }

    Token advance() {
        return tokens.at(pos++);
    }

    Token expect(TokenType type, const std::string& message) {
        if (!check(type))
            throw std::runtime_error(message + " on line " +
                                     std::to_string(current().line));
        return advance();
    }

    void expectWord(const std::string& word) {
        if (!checkWord(word))
            throw std::runtime_error("Expected '" + word + "' on line " +
                                     std::to_string(current().line));
        advance();
    }

    llvm::AllocaInst* createVariable(const std::string& name) {
        llvm::IRBuilder<> temporary(
            &mainFunction->getEntryBlock(),
            mainFunction->getEntryBlock().begin());

        return temporary.CreateAlloca(
            llvm::Type::getInt32Ty(context), nullptr, name);
    }

    llvm::Value* parsePrimary() {
        if (check(TokenType::Number)) {
            Token number = advance();
            return llvm::ConstantInt::get(
                llvm::Type::getInt32Ty(context),
                std::stoll(number.text)
            );
        }

        if (check(TokenType::Identifier)) {
            Token name = advance();
            auto it = variables.find(name.text);

            if (it == variables.end()) {
                throw std::runtime_error(
                    "Undefined variable '" + name.text +
                    "' on line " + std::to_string(name.line)
                );
            }

            return builder.CreateLoad(
                llvm::Type::getInt32Ty(context),
                it->second,
                name.text
            );
        }

        if (check(TokenType::LeftParen)) {
            advance();
            llvm::Value* value = parseExpression();
            expect(TokenType::RightParen, "Expected ')'");
            return value;
        }

        throw std::runtime_error(
            "Expected number, variable or '(' on line " +
            std::to_string(current().line)
        );
    }

    llvm::Value* parseUnary() {
        if (check(TokenType::Minus)) {
            advance();
            llvm::Value* value = parseUnary();

            if (!value->getType()->isIntegerTy(32))
                throw std::runtime_error("Unary minus requires an integer");

            return builder.CreateNeg(value, "negative");
        }

        if (check(TokenType::Bang)) {
            advance();
            llvm::Value* value = parseUnary();

            if (!value->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical NOT requires a comparison expression"
                );

            return builder.CreateICmpEQ(
    value,
    llvm::ConstantInt::getFalse(context),
    "logical.not"
);
        }

        return parsePrimary();
    }

    llvm::Value* parseMultiplicative() {
        llvm::Value* left = parseUnary();

        while (check(TokenType::Star) || check(TokenType::Slash)) {
            TokenType operation = advance().type;
            llvm::Value* right = parseUnary();

            if (!left->getType()->isIntegerTy(32) ||
                !right->getType()->isIntegerTy(32))
                throw std::runtime_error(
                    "Arithmetic requires integer operands"
                );

            if (operation == TokenType::Star)
                left = builder.CreateMul(left, right, "multiply");
            else
                left = builder.CreateSDiv(left, right, "divide");
        }

        return left;
    }

    llvm::Value* parseAdditive() {
        llvm::Value* left = parseMultiplicative();

        while (check(TokenType::Plus) || check(TokenType::Minus)) {
            TokenType operation = advance().type;
            llvm::Value* right = parseMultiplicative();

            if (!left->getType()->isIntegerTy(32) ||
                !right->getType()->isIntegerTy(32))
                throw std::runtime_error(
                    "Arithmetic requires integer operands"
                );

            if (operation == TokenType::Plus)
                left = builder.CreateAdd(left, right, "add");
            else
                left = builder.CreateSub(left, right, "subtract");
        }

        return left;
    }

    llvm::Value* parseComparison() {
        llvm::Value* left = parseAdditive();

        if (check(TokenType::EqualEqual) ||
            check(TokenType::BangEqual) ||
            check(TokenType::Less) ||
            check(TokenType::LessEqual) ||
            check(TokenType::Greater) ||
            check(TokenType::GreaterEqual)) {

            TokenType operation = advance().type;
            llvm::Value* right = parseAdditive();

            if (!left->getType()->isIntegerTy(32) ||
                !right->getType()->isIntegerTy(32))
                throw std::runtime_error(
                    "Comparison requires integer operands"
                );

            switch (operation) {
                case TokenType::EqualEqual:
                    left = builder.CreateICmpEQ(left, right, "equal");
                    break;
                case TokenType::BangEqual:
                    left = builder.CreateICmpNE(left, right, "not.equal");
                    break;
                case TokenType::Less:
                    left = builder.CreateICmpSLT(left, right, "less");
                    break;
                case TokenType::LessEqual:
                    left = builder.CreateICmpSLE(left, right, "less.equal");
                    break;
                case TokenType::Greater:
                    left = builder.CreateICmpSGT(left, right, "greater");
                    break;
                case TokenType::GreaterEqual:
                    left = builder.CreateICmpSGE(left, right, "greater.equal");
                    break;
                default:
                    break;
            }
        }

        return left;
    }

    llvm::Value* parseLogicalAnd() {
        llvm::Value* left = parseComparison();

        while (check(TokenType::LogicalAnd)) {
            advance();
            llvm::Value* right = parseComparison();

            if (!left->getType()->isIntegerTy(1) ||
                !right->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical AND requires comparison expressions"
                );

            left = builder.CreateAnd(left, right, "logical.and");
        }

        return left;
    }

    llvm::Value* parseLogicalOr() {
        llvm::Value* left = parseLogicalAnd();

        while (check(TokenType::LogicalOr)) {
            advance();
            llvm::Value* right = parseLogicalAnd();

            if (!left->getType()->isIntegerTy(1) ||
                !right->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical OR requires comparison expressions"
                );

            left = builder.CreateOr(left, right, "logical.or");
        }

        return left;
    }

    llvm::Value* parseExpression() {
        return parseLogicalOr();
    }

    void parseVariable() {
        expectWord("int");
        Token name = expect(TokenType::Identifier, "Expected variable name");
        expect(TokenType::Equal, "Expected '='");

        llvm::Value* value = parseExpression();
        expect(TokenType::Semicolon, "Expected ';'");

        if (variables.count(name.text))
            throw std::runtime_error("Variable already declared: " + name.text);

        auto* storage = createVariable(name.text);
        builder.CreateStore(value, storage);
        variables[name.text] = storage;
    }

    void parsePrint() {
        expectWord("loveprint");
        expect(TokenType::LeftParen, "Expected '('");
        llvm::Value* value = parseExpression();
        expect(TokenType::RightParen, "Expected ')'");
        expect(TokenType::Semicolon, "Expected ';'");

        auto* format = builder.CreateGlobalString("%d\n");
        llvm::Value* arguments[] = {format, value};
        builder.CreateCall(
            printfFunction->getFunctionType(),
            printfFunction,
            arguments
        );
    }

    void parseReturn() {
        expectWord("lovereturn");
        llvm::Value* value = parseExpression();
        expect(TokenType::Semicolon, "Expected ';'");
        builder.CreateRet(value);
    }

public:
    explicit Compiler(const std::vector<Token>& tokens)
        : tokens(tokens), module("LoveCModule", context), builder(context) {}

    llvm::Module& compile() {
        expectWord("lovefn");
        Token name = expect(TokenType::Identifier, "Expected function name");

        if (name.text != "main")
            throw std::runtime_error("Only main() is supported in this version");

        expect(TokenType::LeftParen, "Expected '('");
        expect(TokenType::RightParen, "Expected ')'");
        expect(TokenType::LeftBrace, "Expected '{'");

        auto* intType = llvm::Type::getInt32Ty(context);
        auto* functionType = llvm::FunctionType::get(intType, false);

        mainFunction = llvm::Function::Create(
            functionType, llvm::Function::ExternalLinkage, "main", module);

        auto* entry = llvm::BasicBlock::Create(context, "entry", mainFunction);
        builder.SetInsertPoint(entry);

        auto* printfType = llvm::FunctionType::get(
            intType,
            {llvm::PointerType::getUnqual(context)},
            true);

        printfFunction = llvm::Function::Create(
            printfType, llvm::Function::ExternalLinkage, "printf", module);

        while (!check(TokenType::RightBrace) && !check(TokenType::End)) {
            if (checkWord("int")) {
                parseVariable();
            } else if (checkWord("loveprint")) {
                parsePrint();
            } else if (checkWord("lovereturn")) {
                parseReturn();
                expect(TokenType::RightBrace, "Expected '}'");
                break;
            } else {
                throw std::runtime_error(
                    "Unknown statement '" + current().text + "' on line " +
                    std::to_string(current().line));
            }
        }

        if (!builder.GetInsertBlock()->getTerminator())
            builder.CreateRet(llvm::ConstantInt::get(intType, 0));

        if (check(TokenType::RightBrace))
            advance();

        expect(TokenType::End, "Unexpected content after main");

        if (llvm::verifyModule(module, &llvm::errs()))
            throw std::runtime_error("LLVM verification failed");

        return module;
    }
};

bool runClang(const std::string& irPath, const std::string& outputPath) {
    pid_t pid = fork();

    if (pid < 0)
        throw std::runtime_error("Could not start Clang");

    if (pid == 0) {
        execlp("clang", "clang", "-Wno-override-module",
              irPath.c_str(), "-o", outputPath.c_str(),
              static_cast<char*>(nullptr));
        _exit(127);
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0)
        throw std::runtime_error("Could not wait for Clang");

    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(int argc, char* argv[]) {
    if (argc != 4 || std::string(argv[2]) != "-o") {
        std::cerr << "LoveC Native Compiler 0.2.0\n"
                  << "Usage: lovec <source.lc> -o <output>\n";
        return 1;
    }

    std::string sourcePath = argv[1];
    std::string outputPath = argv[3];
    std::string irPath = outputPath + ".lovec.ll";

    try {
        std::ifstream input(sourcePath);
        if (!input)
            throw std::runtime_error("Cannot open: " + sourcePath);

        std::stringstream buffer;
        buffer << input.rdbuf();

        Lexer lexer(buffer.str());
        Compiler compiler(lexer.tokenize());
        llvm::Module& module = compiler.compile();

        std::error_code error;
        llvm::raw_fd_ostream irFile(irPath, error);
        if (error)
            throw std::runtime_error("Cannot write LLVM IR: " + error.message());

        module.print(irFile, nullptr);
        irFile.close();

        std::cout << "LoveC: Compiling " << sourcePath << "\n";

        if (!runClang(irPath, outputPath))
            throw std::runtime_error("Clang failed to build executable");

        std::filesystem::remove(irPath);
        std::cout << "LoveC: Built executable: " << outputPath << "\n";
    } catch (const std::exception& error) {
        std::cerr << "LoveC Error: " << error.what() << "\n";
        return 1;
    }

    return 0;
}
