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
    Identifier, Number, StringLiteral,
    Plus, Minus, Star, Slash,
    LeftParen, RightParen,
    LeftBrace, RightBrace,
    Semicolon, Comma, Equal,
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

            if (c == '"') {
                int stringLine = line;
                ++pos;
                std::string value;
                bool terminated = false;

                while (pos < source.size()) {
                    char ch = source[pos++];

                    if (ch == '"') {
                        terminated = true;
                        break;
                    }

                    if (ch == '\n') {
                        throw std::runtime_error(
                            "Unterminated string on line " +
                            std::to_string(stringLine)
                        );
                    }

                    if (ch == '\\') {
                        if (pos >= source.size())
                            throw std::runtime_error(
                                "Incomplete string escape on line " +
                                std::to_string(stringLine)
                            );

                        char escaped = source[pos++];
                        switch (escaped) {
                            case 'n': value += '\n'; break;
                            case 't': value += '\t'; break;
                            case '"': value += '"'; break;
                            case '\\': value += '\\'; break;
                            default:
                                throw std::runtime_error(
                                    "Unknown string escape on line " +
                                    std::to_string(stringLine)
                                );
                        }
                    } else {
                        value += ch;
                    }
                }

                if (!terminated)
                    throw std::runtime_error(
                        "Unterminated string on line " +
                        std::to_string(stringLine)
                    );

                result.push_back({
                    TokenType::StringLiteral, value, stringLine
                });
                continue;
            }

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

                if (pos < source.size() && source[pos] == '.' &&
                    pos + 1 < source.size() &&
                    std::isdigit(static_cast<unsigned char>(source[pos + 1]))) {
                    ++pos;

                    while (pos < source.size() &&
                           std::isdigit(static_cast<unsigned char>(source[pos])))
                        ++pos;
                }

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
                case ',': type = TokenType::Comma; break;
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
    struct LoopContext {
        llvm::BasicBlock* breakTarget;
        llvm::BasicBlock* continueTarget;
    };

    std::vector<LoopContext> loopStack;

    std::vector<Token> tokens;
    size_t pos = 0;

    llvm::LLVMContext context;
    llvm::Module module;
    llvm::IRBuilder<> builder;

    llvm::Function* mainFunction = nullptr;
    llvm::Function* currentFunction = nullptr;
    llvm::Function* printfFunction = nullptr;

    struct VariableInfo {
        llvm::AllocaInst* storage;
        llvm::Type* type;
    };

    using VariableScope =
        std::unordered_map<std::string, VariableInfo>;

    std::vector<VariableScope> scopes;

    enum class InferredType {
        Unknown,
        Void,
        Int,
        Bool,
        Float,
        String
    };

    struct FunctionDeclaration {
        std::string name;
        std::vector<std::string> parameterNames;
        std::vector<llvm::Type*> parameterTypes;
        size_t bodyStart;
        size_t bodyEnd;
        bool returnsValue;
        InferredType inferredReturnType = InferredType::Unknown;
    };

    using InferredScope =
        std::unordered_map<std::string, InferredType>;

    struct ExpressionTypeParser {
        const std::vector<Token>& tokens;
        size_t pos;
        size_t end;
        std::vector<InferredScope> scopes;
        const std::unordered_map<std::string, InferredType>& functionTypes;

        ExpressionTypeParser(
            const std::vector<Token>& tokens,
            size_t start,
            size_t end,
            std::vector<InferredScope> scopes,
            const std::unordered_map<std::string, InferredType>& functionTypes
        ) : tokens(tokens), pos(start), end(end),
            scopes(std::move(scopes)), functionTypes(functionTypes) {}

        const Token& current() const {
            if (pos >= end)
                throw std::runtime_error(
                    "Unexpected end of expression during type inference"
                );
            return tokens.at(pos);
        }

        bool check(TokenType type) const {
            return pos < end && tokens.at(pos).type == type;
        }

        bool checkWord(const std::string& word) const {
            return check(TokenType::Identifier) &&
                   current().text == word;
        }

        Token advance() {
            if (pos >= end)
                throw std::runtime_error(
                    "Unexpected end of expression during type inference"
                );
            return tokens.at(pos++);
        }

        bool match(TokenType type) {
            if (!check(type))
                return false;
            advance();
            return true;
        }

        InferredType findVariableType(const std::string& name) const {
            for (auto scope = scopes.rbegin();
                 scope != scopes.rend(); ++scope) {
                auto it = scope->find(name);
                if (it != scope->end())
                    return it->second;
            }

            throw std::runtime_error(
                "Unknown variable '" + name +
                "' during return type inference"
            );
        }

        InferredType parsePrimary() {
            if (check(TokenType::Number)) {
                std::string value = advance().text;
                return value.find('.') != std::string::npos
                    ? InferredType::Float
                    : InferredType::Int;
            }

            if (check(TokenType::StringLiteral)) {
                advance();
                return InferredType::String;
            }

            if (match(TokenType::LeftParen)) {
                InferredType type = parseExpression();

                if (!match(TokenType::RightParen))
                    throw std::runtime_error(
                        "Expected ')' during return type inference"
                    );

                return type;
            }

            if (check(TokenType::Identifier)) {
                std::string name = advance().text;

                if (name == "true" || name == "false")
                    return InferredType::Bool;

                if (check(TokenType::LeftParen)) {
                    advance();

                    if (!check(TokenType::RightParen)) {
                        parseExpression();

                        while (match(TokenType::Comma))
                            parseExpression();
                    }

                    if (!match(TokenType::RightParen))
                        throw std::runtime_error(
                            "Expected ')' after function call during inference"
                        );

                    auto function = functionTypes.find(name);
                    if (function == functionTypes.end())
                        throw std::runtime_error(
                            "Unknown function '" + name +
                            "' during return type inference"
                        );

                    return function->second;
                }

                return findVariableType(name);
            }

            throw std::runtime_error(
                "Unsupported expression during return type inference"
            );
        }

        InferredType parseUnary() {
            if (match(TokenType::Minus)) {
                InferredType type = parseUnary();

                if (type == InferredType::Unknown)
                    return type;

                if (type != InferredType::Int &&
                    type != InferredType::Float)
                    throw std::runtime_error(
                        "Unary '-' requires a numeric operand"
                    );

                return type;
            }

            if (match(TokenType::Bang)) {
                InferredType type = parseUnary();

                if (type == InferredType::Unknown)
                    return type;

                if (type != InferredType::Bool)
                    throw std::runtime_error(
                        "Logical '!' requires a boolean operand"
                    );

                return InferredType::Bool;
            }

            return parsePrimary();
        }

        InferredType parseMultiplicative() {
            InferredType left = parseUnary();

            while (check(TokenType::Star) ||
                   check(TokenType::Slash)) {
                advance();
                InferredType right = parseUnary();

                if (left == InferredType::Unknown ||
                    right == InferredType::Unknown) {
                    left = InferredType::Unknown;
                    continue;
                }

                if (left != right ||
                    (left != InferredType::Int &&
                     left != InferredType::Float))
                    throw std::runtime_error(
                        "Arithmetic requires matching numeric types"
                    );
            }

            return left;
        }

        InferredType parseAdditive() {
            InferredType left = parseMultiplicative();

            while (check(TokenType::Plus) ||
                   check(TokenType::Minus)) {
                advance();
                InferredType right = parseMultiplicative();

                if (left == InferredType::Unknown ||
                    right == InferredType::Unknown) {
                    left = InferredType::Unknown;
                    continue;
                }

                if (left != right ||
                    (left != InferredType::Int &&
                     left != InferredType::Float))
                    throw std::runtime_error(
                        "Arithmetic requires matching numeric types"
                    );
            }

            return left;
        }

        InferredType parseComparison() {
            InferredType left = parseAdditive();

            while (check(TokenType::EqualEqual) ||
                   check(TokenType::BangEqual) ||
                   check(TokenType::Less) ||
                   check(TokenType::LessEqual) ||
                   check(TokenType::Greater) ||
                   check(TokenType::GreaterEqual)) {
                advance();
                InferredType right = parseAdditive();

                if (left == InferredType::Unknown ||
                    right == InferredType::Unknown) {
                    left = InferredType::Unknown;
                    continue;
                }

                if (left != right ||
                    (left != InferredType::Int &&
                     left != InferredType::Float))
                    throw std::runtime_error(
                        "Comparison requires matching numeric types"
                    );

                left = InferredType::Bool;
            }

            return left;
        }

        InferredType parseLogicalAnd() {
            InferredType left = parseComparison();

            while (match(TokenType::LogicalAnd)) {
                InferredType right = parseComparison();

                if (left == InferredType::Unknown ||
                    right == InferredType::Unknown) {
                    left = InferredType::Unknown;
                    continue;
                }

                if (left != InferredType::Bool ||
                    right != InferredType::Bool)
                    throw std::runtime_error(
                        "Logical '&&' requires boolean operands"
                    );

                left = InferredType::Bool;
            }

            return left;
        }

        InferredType parseLogicalOr() {
            InferredType left = parseLogicalAnd();

            while (match(TokenType::LogicalOr)) {
                InferredType right = parseLogicalAnd();

                if (left == InferredType::Unknown ||
                    right == InferredType::Unknown) {
                    left = InferredType::Unknown;
                    continue;
                }

                if (left != InferredType::Bool ||
                    right != InferredType::Bool)
                    throw std::runtime_error(
                        "Logical '||' requires boolean operands"
                    );

                left = InferredType::Bool;
            }

            return left;
        }

        InferredType parseExpression() {
            return parseLogicalOr();
        }

        InferredType parse() {
            InferredType result = parseExpression();

            if (pos != end)
                throw std::runtime_error(
                    "Unexpected token after expression during type inference"
                );

            return result;
        }
    };

    VariableInfo* findVariable(const std::string& name) {
        for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
            auto it = scope->find(name);
            if (it != scope->end())
                return &it->second;
        }
        return nullptr;
    }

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

    llvm::AllocaInst* createVariable(
        const std::string& name,
        llvm::Type* type
    ) {
        llvm::IRBuilder<> temporary(
            &currentFunction->getEntryBlock(),
            currentFunction->getEntryBlock().begin()
        );

        return temporary.CreateAlloca(type, nullptr, name);
    }

    llvm::Value* parsePrimary() {
        if (check(TokenType::StringLiteral)) {
            Token value = advance();
            auto* global = builder.CreateGlobalString(value.text, ".string");
            return builder.CreateInBoundsGEP(
                global->getValueType(),
                global,
                {builder.getInt32(0), builder.getInt32(0)}
            );
        }

        if (check(TokenType::Number)) {
            Token number = advance();

            if (number.text.find('.') != std::string::npos) {
                return llvm::ConstantFP::get(
                    llvm::Type::getFloatTy(context),
                    std::stof(number.text)
                );
            }

            return llvm::ConstantInt::get(
                llvm::Type::getInt32Ty(context),
                std::stoll(number.text)
            );
        }

        if (checkWord("true")) {
            advance();
            return llvm::ConstantInt::get(
                llvm::Type::getInt1Ty(context), 1
            );
        }

        if (checkWord("false")) {
            advance();
            return llvm::ConstantInt::get(
                llvm::Type::getInt1Ty(context), 0
            );
        }

        if (check(TokenType::Identifier) &&
            pos + 1 < tokens.size() &&
            tokens[pos + 1].type == TokenType::LeftParen) {
            return parseFunctionCallExpression();
        }

        if (check(TokenType::Identifier)) {
            Token name = advance();
            VariableInfo* variable = findVariable(name.text);

            if (!variable) {
                throw std::runtime_error(
                    "Undefined variable '" + name.text +
                    "' on line " + std::to_string(name.line)
                );
            }

            return builder.CreateLoad(
                variable->type,
                variable->storage,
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
            "Expected number, string, variable or '(' on line " +
            std::to_string(current().line)
        );
    }

    llvm::Value* parseUnary() {
        if (check(TokenType::Minus)) {
            advance();
            llvm::Value* value = parseUnary();

            if (value->getType()->isFloatTy())
                return builder.CreateFNeg(value, "float.negative");

            if (!value->getType()->isIntegerTy(32))
                throw std::runtime_error(
                    "Unary minus requires a numeric value"
                );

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

            if (left->getType() != right->getType() ||
                (!left->getType()->isIntegerTy(32) &&
                 !left->getType()->isFloatTy()))
                throw std::runtime_error(
                    "Arithmetic requires operands of the same numeric type"
                );

            if (left->getType()->isFloatTy()) {
                if (operation == TokenType::Star)
                    left = builder.CreateFMul(left, right, "float.multiply");
                else
                    left = builder.CreateFDiv(left, right, "float.divide");
            } else {
                if (operation == TokenType::Star)
                    left = builder.CreateMul(left, right, "multiply");
                else
                    left = builder.CreateSDiv(left, right, "divide");
            }
        }

        return left;
    }

    llvm::Value* parseAdditive() {
        llvm::Value* left = parseMultiplicative();

        while (check(TokenType::Plus) || check(TokenType::Minus)) {
            TokenType operation = advance().type;
            llvm::Value* right = parseMultiplicative();

            if (left->getType() != right->getType() ||
                (!left->getType()->isIntegerTy(32) &&
                 !left->getType()->isFloatTy()))
                throw std::runtime_error(
                    "Arithmetic requires operands of the same numeric type"
                );

            if (left->getType()->isFloatTy()) {
                if (operation == TokenType::Plus)
                    left = builder.CreateFAdd(left, right, "float.add");
                else
                    left = builder.CreateFSub(left, right, "float.subtract");
            } else {
                if (operation == TokenType::Plus)
                    left = builder.CreateAdd(left, right, "add");
                else
                    left = builder.CreateSub(left, right, "subtract");
            }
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

            if (left->getType() != right->getType() ||
                (!left->getType()->isIntegerTy(32) &&
                 !left->getType()->isFloatTy()))
                throw std::runtime_error(
                    "Comparison requires operands of the same numeric type"
                );

            if (left->getType()->isFloatTy()) {
                switch (operation) {
                    case TokenType::EqualEqual:
                        left = builder.CreateFCmpOEQ(left, right, "float.equal");
                        break;
                    case TokenType::BangEqual:
                        left = builder.CreateFCmpONE(left, right, "float.not.equal");
                        break;
                    case TokenType::Less:
                        left = builder.CreateFCmpOLT(left, right, "float.less");
                        break;
                    case TokenType::LessEqual:
                        left = builder.CreateFCmpOLE(left, right, "float.less.equal");
                        break;
                    case TokenType::Greater:
                        left = builder.CreateFCmpOGT(left, right, "float.greater");
                        break;
                    case TokenType::GreaterEqual:
                        left = builder.CreateFCmpOGE(left, right, "float.greater.equal");
                        break;
                    default:
                        break;
                }
            } else {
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
        }

        return left;
    }

    llvm::Value* parseLogicalAnd() {
        llvm::Value* left = parseComparison();

        while (check(TokenType::LogicalAnd)) {
            if (!left->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical AND requires comparison expressions"
                );

            advance();

            auto* leftBlock = builder.GetInsertBlock();

            auto* rightBlock = llvm::BasicBlock::Create(
                context, "and.rhs", currentFunction
            );

            auto* mergeBlock = llvm::BasicBlock::Create(
                context, "and.end", currentFunction
            );

            // False skips the right-hand expression.
            builder.CreateCondBr(left, rightBlock, mergeBlock);

            builder.SetInsertPoint(rightBlock);
            llvm::Value* right = parseComparison();

            if (!right->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical AND requires comparison expressions"
                );

            auto* rightEndBlock = builder.GetInsertBlock();
            builder.CreateBr(mergeBlock);

            builder.SetInsertPoint(mergeBlock);

            auto* result = builder.CreatePHI(
                llvm::Type::getInt1Ty(context), 2, "logical.and"
            );

            result->addIncoming(
                llvm::ConstantInt::getFalse(context), leftBlock
            );
            result->addIncoming(right, rightEndBlock);

            left = result;
        }

        return left;
    }

    llvm::Value* parseLogicalOr() {
        llvm::Value* left = parseLogicalAnd();

        while (check(TokenType::LogicalOr)) {
            if (!left->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical OR requires comparison expressions"
                );

            advance();

            auto* leftBlock = builder.GetInsertBlock();

            auto* rightBlock = llvm::BasicBlock::Create(
                context, "or.rhs", currentFunction
            );

            auto* mergeBlock = llvm::BasicBlock::Create(
                context, "or.end", currentFunction
            );

            // True skips the right-hand expression.
            builder.CreateCondBr(left, mergeBlock, rightBlock);

            builder.SetInsertPoint(rightBlock);
            llvm::Value* right = parseLogicalAnd();

            if (!right->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical OR requires comparison expressions"
                );

            auto* rightEndBlock = builder.GetInsertBlock();
            builder.CreateBr(mergeBlock);

            builder.SetInsertPoint(mergeBlock);

            auto* result = builder.CreatePHI(
                llvm::Type::getInt1Ty(context), 2, "logical.or"
            );

            result->addIncoming(
                llvm::ConstantInt::getTrue(context), leftBlock
            );
            result->addIncoming(right, rightEndBlock);

            left = result;
        }

        return left;
    }

    llvm::Value* parseExpression() {
        return parseLogicalOr();
    }

    void parseVariable() {
        bool isString = checkWord("string");
        bool isBool = checkWord("bool");
        bool isFloat = checkWord("float");

        if (!isString && !isBool && !isFloat && !checkWord("int"))
            throw std::runtime_error("Expected int, float, bool or string");

        if (isString)
            expectWord("string");
        else if (isBool)
            expectWord("bool");
        else if (isFloat)
            expectWord("float");
        else
            expectWord("int");

        Token name = expect(TokenType::Identifier, "Expected variable name");
        expect(TokenType::Equal, "Expected '='");

        llvm::Value* value = parseExpression();
        expect(TokenType::Semicolon, "Expected ';'");

        if (scopes.empty())
            throw std::runtime_error("Internal error: no active variable scope");

        if (scopes.back().count(name.text))
            throw std::runtime_error(
                "Variable already declared in this scope: " + name.text
            );

        llvm::Type* expectedType;

        if (isString)
            expectedType = llvm::PointerType::getUnqual(context);
        else if (isBool)
            expectedType = llvm::Type::getInt1Ty(context);
        else if (isFloat)
            expectedType = llvm::Type::getFloatTy(context);
        else
            expectedType = llvm::Type::getInt32Ty(context);

        if (value->getType() != expectedType)
            throw std::runtime_error(
                isString ? "String initializer requires a string value" :
                isBool ? "Boolean initializer requires a boolean value" :
                isFloat ? "Float initializer requires a floating-point value" :
                         "Integer initializer requires an integer value"
            );

        auto* storage = createVariable(name.text, expectedType);
        builder.CreateStore(value, storage);
        scopes.back()[name.text] = {storage, expectedType};
    }

    void parseAssignment() {
        Token name = expect(TokenType::Identifier, "Expected variable name");

        VariableInfo* variable = findVariable(name.text);
        if (!variable)
            throw std::runtime_error("Unknown variable: " + name.text);

        expect(TokenType::Equal, "Expected '='");

        llvm::Value* value = parseExpression();

        if (value->getType() != variable->type)
            throw std::runtime_error(
                "Assignment type does not match variable '" + name.text + "'"
            );

        expect(TokenType::Semicolon, "Expected ';'");
        builder.CreateStore(value, variable->storage);
    }

    void parsePrint() {
        expectWord("loveprint");
        expect(TokenType::LeftParen, "Expected '('");

        std::vector<llvm::Value*> values;
        values.push_back(parseExpression());

        while (check(TokenType::Comma)) {
            advance();
            values.push_back(parseExpression());
        }

        expect(TokenType::RightParen, "Expected ')'");
        expect(TokenType::Semicolon, "Expected ';'");

        std::string formatText;

        std::vector<llvm::Value*> arguments;

        for (size_t i = 0; i < values.size(); ++i) {
            llvm::Value* value = values[i];

            if (i > 0)
                formatText += " ";

            if (value->getType()->isIntegerTy(1)) {
                formatText += "%d";
                value = builder.CreateZExt(
                    value,
                    llvm::Type::getInt32Ty(context),
                    "print.boolean"
                );
            } else if (value->getType()->isIntegerTy(32)) {
                formatText += "%d";
            } else if (value->getType()->isPointerTy()) {
                formatText += "%s";
            } else {
                throw std::runtime_error(
                    "loveprint supports integers, booleans and strings"
                );
            }

            arguments.push_back(value);
        }

        formatText += "\n";

        auto* formatGlobal = builder.CreateGlobalString(formatText);
        llvm::Value* format = builder.CreateInBoundsGEP(
            formatGlobal->getValueType(),
            formatGlobal,
            {builder.getInt32(0), builder.getInt32(0)}
        );

        arguments.insert(arguments.begin(), format);

        builder.CreateCall(
            printfFunction->getFunctionType(),
            printfFunction,
            arguments
        );
    }

    void parseMessage() {
        expectWord("lovemessage");
        expect(TokenType::LeftParen, "Expected '('");

        llvm::Value* value = parseExpression();

        expect(TokenType::RightParen, "Expected ')'");
        expect(TokenType::Semicolon, "Expected ';'");

        if (!value->getType()->isPointerTy())
            throw std::runtime_error(
                "lovemessage requires a string value"
            );

        auto* formatGlobal = builder.CreateGlobalString("%s\n");

        llvm::Value* format = builder.CreateInBoundsGEP(
            formatGlobal->getValueType(),
            formatGlobal,
            {builder.getInt32(0), builder.getInt32(0)}
        );

        llvm::Value* arguments[] = {format, value};

        builder.CreateCall(
            printfFunction->getFunctionType(),
            printfFunction,
            arguments
        );
    }

    void parseReturn() {
        expectWord("lovereturn");

        if (currentFunction->getReturnType()->isVoidTy())
            throw std::runtime_error(
                "Void functions cannot return a value"
            );

        llvm::Value* value = parseExpression();

        if (!value ||
            value->getType() != currentFunction->getReturnType())
            throw std::runtime_error(
                "Return value type does not match inferred function return type"
            );

        expect(TokenType::Semicolon, "Expected ';'");
        builder.CreateRet(value);
    }

    void parseBlockContents() {
        while (!check(TokenType::RightBrace) &&
               !check(TokenType::End)) {

            if (builder.GetInsertBlock()->hasTerminator())
                throw std::runtime_error(
                    "Unreachable statement after return on line " +
                    std::to_string(current().line)
                );

            parseStatement();
        }
    }

    void parseBlock() {
        expect(TokenType::LeftBrace, "Expected '{'");
        scopes.emplace_back();
        parseBlockContents();
        expect(TokenType::RightBrace, "Expected '}'");
        scopes.pop_back();
    }

    void parseIf() {
        auto* mergeBlock = llvm::BasicBlock::Create(
            context, "if.end", currentFunction
        );

        bool hasElse = false;
        bool firstCondition = true;

        while (true) {
            if (firstCondition) {
                expectWord("loveif");
                firstCondition = false;
            } else {
                expectWord("if");
            }

            expect(TokenType::LeftParen, "Expected '('");

            llvm::Value* condition = parseExpression();

            expect(TokenType::RightParen, "Expected ')'");

            if (!condition->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "loveif requires a comparison expression"
                );

            auto* thenBlock = llvm::BasicBlock::Create(
                context, "if.then", currentFunction
            );

            auto* nextBlock = llvm::BasicBlock::Create(
                context, "if.next", currentFunction
            );

            builder.CreateCondBr(condition, thenBlock, nextBlock);

            builder.SetInsertPoint(thenBlock);
            parseBlock();

            if (!builder.GetInsertBlock()->hasTerminator())
                builder.CreateBr(mergeBlock);

            builder.SetInsertPoint(nextBlock);

            if (!checkWord("loveelse"))
                break;

            advance();

            if (checkWord("if")) {
                hasElse = true;
                continue;
            }

            parseBlock();

            if (!builder.GetInsertBlock()->hasTerminator())
                builder.CreateBr(mergeBlock);

            hasElse = true;
            break;
        }

        if (!hasElse && !builder.GetInsertBlock()->hasTerminator())
            builder.CreateBr(mergeBlock);

        builder.SetInsertPoint(mergeBlock);
    }

    void parseWhile() {
        expectWord("lovewhile");
        expect(TokenType::LeftParen, "Expected '('");

        auto* conditionBlock = llvm::BasicBlock::Create(
            context, "while.condition", currentFunction
        );

        auto* bodyBlock = llvm::BasicBlock::Create(
            context, "while.body", currentFunction
        );

        auto* exitBlock = llvm::BasicBlock::Create(
            context, "while.end", currentFunction
        );

        builder.CreateBr(conditionBlock);

        // Evaluate the condition on every iteration.
        builder.SetInsertPoint(conditionBlock);

        llvm::Value* condition = parseExpression();

        expect(TokenType::RightParen, "Expected ')'");

        if (!condition->getType()->isIntegerTy(1))
            throw std::runtime_error(
                "lovewhile requires a comparison expression"
            );

        builder.CreateCondBr(condition, bodyBlock, exitBlock);

        // Compile the loop body with its own loop context.
        loopStack.push_back({exitBlock, conditionBlock});

        builder.SetInsertPoint(bodyBlock);
        parseBlock();

        if (!builder.GetInsertBlock()->hasTerminator())
            builder.CreateBr(conditionBlock);

        loopStack.pop_back();

        builder.SetInsertPoint(exitBlock);
    }

    void parseFor() {
        expectWord("lovefor");
        expect(TokenType::LeftParen, "Expected '('");
        scopes.emplace_back();

        // Initialization.
        if (checkWord("int") || checkWord("float") ||
            checkWord("bool") || checkWord("string")) {
            parseVariable();
        } else if (
            check(TokenType::Identifier) &&
            pos + 1 < tokens.size() &&
            tokens[pos + 1].type == TokenType::Equal
        ) {
            parseAssignment();
        } else {
            throw std::runtime_error(
                "Expected variable declaration or assignment in lovefor"
            );
        }

        auto* conditionBlock = llvm::BasicBlock::Create(
            context, "for.condition", currentFunction
        );

        auto* bodyBlock = llvm::BasicBlock::Create(
            context, "for.body", currentFunction
        );

        auto* incrementBlock = llvm::BasicBlock::Create(
            context, "for.increment", currentFunction
        );

        auto* exitBlock = llvm::BasicBlock::Create(
            context, "for.end", currentFunction
        );

        builder.CreateBr(conditionBlock);

        // Condition.
        builder.SetInsertPoint(conditionBlock);

        llvm::Value* condition = parseExpression();
        expect(TokenType::Semicolon, "Expected ';' after lovefor condition");

        if (!condition->getType()->isIntegerTy(1))
            throw std::runtime_error(
                "lovefor requires a comparison expression"
            );

        builder.CreateCondBr(condition, bodyBlock, exitBlock);

        // Parse and generate the increment BEFORE parsing the body.
        builder.SetInsertPoint(incrementBlock);

        Token variable = expect(
            TokenType::Identifier,
            "Expected variable name in lovefor increment"
        );

        VariableInfo* loopVariable = findVariable(variable.text);

        if (!loopVariable)
            throw std::runtime_error(
                "Unknown variable in lovefor increment: " + variable.text
            );

        if (!loopVariable->type->isIntegerTy(32))
            throw std::runtime_error(
                "lovefor increment requires an integer variable"
            );

        llvm::AllocaInst* storage = loopVariable->storage;

        expect(TokenType::Equal, "Expected '=' in lovefor increment");

        llvm::Value* incrementValue = parseExpression();

        if (!incrementValue->getType()->isIntegerTy(32))
            throw std::runtime_error(
                "lovefor increment requires an integer value"
            );

        expect(TokenType::RightParen, "Expected ')' after lovefor increment");

        builder.CreateStore(incrementValue, storage);
        builder.CreateBr(conditionBlock);

        // Continue jumps to increment; break jumps to exit.
        loopStack.push_back({exitBlock, incrementBlock});

        // Body.
        builder.SetInsertPoint(bodyBlock);
        parseBlock();

        if (!builder.GetInsertBlock()->hasTerminator())
            builder.CreateBr(incrementBlock);

        loopStack.pop_back();

        builder.SetInsertPoint(exitBlock);
        scopes.pop_back();
    }

    void parseBreak() {
        expectWord("lovebreak");
        expect(TokenType::Semicolon, "Expected ';'");

        if (loopStack.empty())
            throw std::runtime_error(
                "lovebreak can only be used inside a loop"
            );

        builder.CreateBr(loopStack.back().breakTarget);
    }

    void parseContinue() {
        expectWord("lovecontinue");
        expect(TokenType::Semicolon, "Expected ';'");

        if (loopStack.empty())
            throw std::runtime_error(
                "lovecontinue can only be used inside a loop"
            );

        builder.CreateBr(loopStack.back().continueTarget);
    }

    llvm::Value* parseFunctionCall(bool asExpression) {
        Token name = expect(
            TokenType::Identifier,
            "Expected function name"
        );

        llvm::Function* function = module.getFunction(name.text);

        if (!function)
            throw std::runtime_error(
                "Unknown function '" + name.text +
                "' on line " + std::to_string(name.line)
            );

        expect(TokenType::LeftParen, "Expected '('");

        std::vector<llvm::Value*> arguments;
        unsigned parameterCount =
            function->getFunctionType()->getNumParams();

        if (!check(TokenType::RightParen)) {
            arguments.push_back(parseExpression());

            while (check(TokenType::Comma)) {
                advance();
                arguments.push_back(parseExpression());
            }
        }

        expect(TokenType::RightParen, "Expected ')'");

        if (arguments.size() != parameterCount)
            throw std::runtime_error(
                "Incorrect number of arguments for function '" +
                name.text + "': expected " +
                std::to_string(parameterCount) + ", got " +
                std::to_string(arguments.size())
            );

        for (size_t i = 0; i < arguments.size(); ++i) {
            llvm::Type* argumentType = arguments[i]->getType();
            llvm::Type* parameterType =
                function->getFunctionType()->getParamType(i);

            if (argumentType != parameterType)
                throw std::runtime_error(
                    "Type mismatch for argument " +
                    std::to_string(i + 1) +
                    " in call to function '" + name.text + "'"
                );
        }

        if (asExpression &&
            function->getReturnType()->isVoidTy()) {
            throw std::runtime_error(
                "Void function '" + name.text +
                "' cannot be used as an expression"
            );
        }

        llvm::CallInst* call = builder.CreateCall(function, arguments);

        if (!asExpression)
            expect(TokenType::Semicolon, "Expected ';'");

        if (function->getReturnType()->isVoidTy())
            return nullptr;

        return call;
    }

    llvm::Value* parseFunctionCallExpression() {
        return parseFunctionCall(true);
    }

    void parseFunctionCallStatement() {
        parseFunctionCall(false);
    }

    void parseStatement() {
        if (checkWord("int") || checkWord("float") || checkWord("bool") || checkWord("string")) {
            parseVariable();
        } else if (checkWord("loveprint")) {
            parsePrint();
        } else if (checkWord("lovemessage")) {
            parseMessage();
        } else if (checkWord("lovereturn")) {
            parseReturn();
        } else if (checkWord("loveif")) {
            parseIf();
        } else if (checkWord("lovewhile")) {
            parseWhile();
        } else if (checkWord("lovefor")) {
            parseFor();
        } else if (checkWord("lovebreak")) {
            parseBreak();
        } else if (checkWord("lovecontinue")) {
            parseContinue();
        } else if (
            check(TokenType::Identifier) &&
            pos + 1 < tokens.size() &&
            tokens[pos + 1].type == TokenType::LeftParen
        ) {
            parseFunctionCallStatement();
        } else if (
            check(TokenType::Identifier) &&
            pos + 1 < tokens.size() &&
            tokens[pos + 1].type == TokenType::Equal
        ) {
            parseAssignment();
        } else {
            throw std::runtime_error(
                "Unknown statement '" + current().text +
                "' on line " + std::to_string(current().line)
            );
        }
    }

public:
    explicit Compiler(const std::vector<Token>& tokens)
        : tokens(tokens), module("LoveCModule", context), builder(context) {}

    llvm::Module& compile() {
        std::vector<FunctionDeclaration> declarations;

        // Pass one: locate every function body.
        size_t cursor = 0;

        auto requireToken = [&](size_t index, TokenType type,
                                const std::string& message) {
            if (index >= tokens.size() || tokens[index].type != type)
                throw std::runtime_error(message);
        };

        while (cursor < tokens.size() &&
               tokens[cursor].type != TokenType::End) {

            if (tokens[cursor].type != TokenType::Identifier ||
                tokens[cursor].text != "lovefn") {
                throw std::runtime_error(
                    "Expected 'lovefn' at the beginning of a function"
                );
            }
            ++cursor;

            requireToken(
                cursor, TokenType::Identifier,
                "Expected function name"
            );
            std::string functionName = tokens[cursor].text;
            ++cursor;

            requireToken(
                cursor, TokenType::LeftParen,
                "Expected '(' after function name"
            );
            ++cursor;

            std::vector<std::string> parameterNames;
            std::vector<llvm::Type*> parameterTypes;

            if (cursor >= tokens.size())
                throw std::runtime_error("Unclosed parameter list");

            while (tokens[cursor].type != TokenType::RightParen) {
                if (tokens[cursor].type != TokenType::Identifier ||
                    (tokens[cursor].text != "int" &&
                     tokens[cursor].text != "bool" &&
                     tokens[cursor].text != "float" &&
                     tokens[cursor].text != "string"))
                    throw std::runtime_error(
                        "Expected int, bool, float or string parameter"
                    );

                llvm::Type* parameterType;

                if (tokens[cursor].text == "bool")
                    parameterType = llvm::Type::getInt1Ty(context);
                else if (tokens[cursor].text == "float")
                    parameterType = llvm::Type::getFloatTy(context);
                else if (tokens[cursor].text == "string")
                    parameterType = llvm::PointerType::getUnqual(context);
                else
                    parameterType = llvm::Type::getInt32Ty(context);

                ++cursor;

                requireToken(
                    cursor, TokenType::Identifier,
                    "Expected parameter name"
                );

                std::string parameterName = tokens[cursor].text;

                for (const auto& existing : parameterNames) {
                    if (existing == parameterName)
                        throw std::runtime_error(
                            "Duplicate parameter name: " + parameterName
                        );
                }

                parameterNames.push_back(parameterName);
                parameterTypes.push_back(parameterType);
                ++cursor;

                if (cursor >= tokens.size())
                    throw std::runtime_error("Unclosed parameter list");

                if (tokens[cursor].type == TokenType::Comma) {
                    ++cursor;

                    if (cursor >= tokens.size() ||
                        tokens[cursor].type == TokenType::RightParen)
                        throw std::runtime_error(
                            "Expected parameter after ','"
                        );
                } else if (tokens[cursor].type != TokenType::RightParen) {
                    throw std::runtime_error(
                        "Expected ',' or ')' in parameter list"
                    );
                }
            }

            ++cursor;

            if (functionName == "main" && !parameterNames.empty())
                throw std::runtime_error(
                    "main() cannot have parameters"
                );

            requireToken(
                cursor, TokenType::LeftBrace,
                "Expected '{' before function body"
            );
            ++cursor;

            size_t bodyStart = cursor;
            int braceDepth = 1;

            while (cursor < tokens.size() &&
                   tokens[cursor].type != TokenType::End &&
                   braceDepth > 0) {

                if (tokens[cursor].type == TokenType::LeftBrace)
                    ++braceDepth;
                else if (tokens[cursor].type == TokenType::RightBrace)
                    --braceDepth;

                if (braceDepth > 0)
                    ++cursor;
            }

            if (braceDepth != 0)
                throw std::runtime_error(
                    "Unclosed function body for '" + functionName + "'"
                );

            bool returnsValue = false;

            for (size_t i = bodyStart; i < cursor; ++i) {
                if (tokens[i].type == TokenType::Identifier &&
                    tokens[i].text == "lovereturn") {
                    returnsValue = true;
                    break;
                }
            }

            declarations.push_back({
                functionName,
                parameterNames,
                parameterTypes,
                bodyStart,
                cursor,
                returnsValue
            });

            ++cursor;
        }

        if (declarations.empty())
            throw std::runtime_error("No functions found");


        // Pass two: infer every user function return type before LLVM
        // function registration. Repeated passes resolve forward calls
        // and recursive functions with concrete base returns.

        auto inferredFromLLVM = [&](llvm::Type* type) -> InferredType {
            if (type->isVoidTy()) return InferredType::Void;
            if (type->isIntegerTy(1)) return InferredType::Bool;
            if (type->isIntegerTy(32)) return InferredType::Int;
            if (type->isFloatTy()) return InferredType::Float;
            if (type->isPointerTy()) return InferredType::String;
            return InferredType::Unknown;
        };

        auto llvmFromInferred = [&](InferredType type) -> llvm::Type* {
            switch (type) {
                case InferredType::Void:
                    return llvm::Type::getVoidTy(context);
                case InferredType::Int:
                    return llvm::Type::getInt32Ty(context);
                case InferredType::Bool:
                    return llvm::Type::getInt1Ty(context);
                case InferredType::Float:
                    return llvm::Type::getFloatTy(context);
                case InferredType::String:
                    return llvm::PointerType::getUnqual(context);
                default:
                    return nullptr;
            }
        };

        std::unordered_map<std::string, InferredType> functionReturnTypes;

        for (const auto& declaration : declarations) {
            functionReturnTypes[declaration.name] =
                declaration.name == "main"
                    ? InferredType::Int
                    : InferredType::Unknown;
        }

        std::unordered_map<std::string, bool> hasValueReturn;

        for (const auto& declaration : declarations)
            hasValueReturn[declaration.name] = false;

        bool changed = true;
        size_t inferencePass = 0;
        const size_t maximumInferencePasses = declarations.size() + 2;

        while (changed && inferencePass++ < maximumInferencePasses) {
            changed = false;

            for (auto& declaration : declarations) {
                std::vector<InferredScope> inferredScopes(1);

                for (size_t i = 0;
                     i < declaration.parameterNames.size(); ++i) {
                    inferredScopes.front()[declaration.parameterNames[i]] =
                        inferredFromLLVM(declaration.parameterTypes[i]);
                }

                for (size_t i = declaration.bodyStart;
                     i < declaration.bodyEnd; ++i) {

                    const Token& token = tokens[i];

                    if (token.type == TokenType::LeftBrace) {
                        inferredScopes.emplace_back();
                        continue;
                    }

                    if (token.type == TokenType::RightBrace) {
                        if (inferredScopes.size() > 1)
                            inferredScopes.pop_back();
                        continue;
                    }

                    if (token.type != TokenType::Identifier)
                        continue;

                    if (token.text == "int" || token.text == "bool" ||
                        token.text == "float" || token.text == "string") {

                        if (i + 2 < declaration.bodyEnd &&
                            tokens[i + 1].type == TokenType::Identifier &&
                            tokens[i + 2].type == TokenType::Equal) {

                            InferredType localType =
                                token.text == "int" ? InferredType::Int :
                                token.text == "bool" ? InferredType::Bool :
                                token.text == "float" ? InferredType::Float :
                                InferredType::String;

                            inferredScopes.back()[tokens[i + 1].text] =
                                localType;
                        }

                        continue;
                    }

                    if (token.text != "lovereturn")
                        continue;

                    size_t expressionStart = i + 1;
                    size_t expressionEnd = expressionStart;

                    while (expressionEnd < declaration.bodyEnd &&
                           tokens[expressionEnd].type != TokenType::Semicolon)
                        ++expressionEnd;

                    if (expressionEnd == declaration.bodyEnd)
                        throw std::runtime_error(
                            "Missing ';' after return in function '" +
                            declaration.name + "'"
                        );

                    if (expressionStart == expressionEnd)
                        throw std::runtime_error(
                            "Return value required in function '" +
                            declaration.name + "'"
                        );

                    ExpressionTypeParser parser(
                        tokens,
                        expressionStart,
                        expressionEnd,
                        inferredScopes,
                        functionReturnTypes
                    );

                    InferredType result = parser.parse();

                    if (result == InferredType::Unknown)
                        continue;

                    if (result == InferredType::Void)
                        throw std::runtime_error(
                            "Void function call cannot be returned as a value in '" +
                            declaration.name + "'"
                        );

                    InferredType& currentType =
                        functionReturnTypes[declaration.name];

                    if (declaration.name == "main" &&
                        result != InferredType::Int)
                        throw std::runtime_error(
                            "main() must return an integer"
                        );

                    if (currentType == InferredType::Unknown) {
                        currentType = result;
                        changed = true;
                    } else if (currentType != result) {
                        throw std::runtime_error(
                            "Conflicting return types in function '" +
                            declaration.name + "'"
                        );
                    }

                    hasValueReturn[declaration.name] = true;
                }
            }
        }

        for (auto& declaration : declarations) {
            InferredType result = functionReturnTypes[declaration.name];

            if (declaration.name == "main")
                result = InferredType::Int;
            else if (!hasValueReturn[declaration.name])
                result = InferredType::Void;
            else if (result == InferredType::Unknown)
                throw std::runtime_error(
                    "Could not infer return type for function '" +
                    declaration.name +
                    "'. Recursive return dependencies need a concrete base return."
                );

            declaration.inferredReturnType = result;
            declaration.returnsValue = result != InferredType::Void;
            functionReturnTypes[declaration.name] = result;
        }

        // All return types are now resolved. Registering LLVM functions
        // can safely happen after this point.

        // Declare printf before user functions.
        auto* intType = llvm::Type::getInt32Ty(context);

        auto* printfType = llvm::FunctionType::get(
            intType,
            {llvm::PointerType::getUnqual(context)},
            true
        );

        printfFunction = llvm::Function::Create(
            printfType,
            llvm::Function::ExternalLinkage,
            "printf",
            module
        );

        // Pass two, part A: register every function before compiling bodies.
        size_t mainCount = 0;

        for (const auto& declaration : declarations) {
            if (module.getFunction(declaration.name))
                throw std::runtime_error(
                    "Duplicate or reserved function name: " +
                    declaration.name
                );

            llvm::Type* returnType =
                llvmFromInferred(declaration.inferredReturnType);

            if (!returnType)
                throw std::runtime_error(
                    "Internal error: unresolved return type for '" +
                    declaration.name + "'"
                );

            if (declaration.name == "main") {
                ++mainCount;
            }

            auto* functionType = llvm::FunctionType::get(
                returnType, declaration.parameterTypes, false
            );

            auto* function = llvm::Function::Create(
                functionType,
                llvm::Function::ExternalLinkage,
                declaration.name,
                module
            );

            if (declaration.name == "main")
                mainFunction = function;
        }

        if (mainCount != 1)
            throw std::runtime_error(
                "Exactly one main() function is required"
            );

        // Pass two, part B: compile each function body.
        for (const auto& declaration : declarations) {
            currentFunction = module.getFunction(declaration.name);

            pos = declaration.bodyStart;
            scopes.clear();
            scopes.emplace_back();
            loopStack.clear();

            auto* entry = llvm::BasicBlock::Create(
                context,
                "entry",
                currentFunction
            );

            builder.SetInsertPoint(entry);

            auto argument = currentFunction->arg_begin();

            for (size_t i = 0;
                 i < declaration.parameterNames.size(); ++i) {
                const auto& parameterName =
                    declaration.parameterNames[i];
                llvm::Type* parameterType =
                    declaration.parameterTypes[i];

                argument->setName(parameterName);

                auto* storage = createVariable(
                    parameterName, parameterType
                );
                builder.CreateStore(&*argument, storage);

                scopes.back()[parameterName] = {
                    storage, parameterType
                };

                ++argument;
            }

            parseBlockContents();
            expect(TokenType::RightBrace, "Expected '}'");

            if (pos != declaration.bodyEnd + 1)
                throw std::runtime_error(
                    "Function body parsing did not end at the expected position"
                );

            if (!builder.GetInsertBlock()->hasTerminator()) {
                if (currentFunction->getReturnType()->isVoidTy()) {
                    builder.CreateRetVoid();
                } else {
                    throw std::runtime_error(
                        "Function '" + declaration.name +
                        "' may reach the end without returning a value"
                    );
                }
            }
        }

        currentFunction = nullptr;
        scopes.clear();
        loopStack.clear();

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
        std::cerr << "LoveC Native Compiler 0.4.0\n"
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
