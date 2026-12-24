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
    llvm::Function* printfFunction = nullptr;

    struct VariableInfo {
        llvm::AllocaInst* storage;
        llvm::Type* type;
    };

    using VariableScope =
        std::unordered_map<std::string, VariableInfo>;

    std::vector<VariableScope> scopes;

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
            &mainFunction->getEntryBlock(),
            mainFunction->getEntryBlock().begin()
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
            if (!left->getType()->isIntegerTy(1))
                throw std::runtime_error(
                    "Logical AND requires comparison expressions"
                );

            advance();

            auto* leftBlock = builder.GetInsertBlock();

            auto* rightBlock = llvm::BasicBlock::Create(
                context, "and.rhs", mainFunction
            );

            auto* mergeBlock = llvm::BasicBlock::Create(
                context, "and.end", mainFunction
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
                context, "or.rhs", mainFunction
            );

            auto* mergeBlock = llvm::BasicBlock::Create(
                context, "or.end", mainFunction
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

        if (!isString && !isBool && !checkWord("int"))
            throw std::runtime_error("Expected int, bool or string");

        if (isString)
            expectWord("string");
        else if (isBool)
            expectWord("bool");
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
        else
            expectedType = llvm::Type::getInt32Ty(context);

        if (value->getType() != expectedType)
            throw std::runtime_error(
                isString ? "String initializer requires a string value" :
                isBool ? "Boolean initializer requires a boolean value" :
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
        llvm::Value* value = parseExpression();

        if (!value->getType()->isIntegerTy(32))
            throw std::runtime_error("Return value must be an integer");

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
            context, "if.end", mainFunction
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
                context, "if.then", mainFunction
            );

            auto* nextBlock = llvm::BasicBlock::Create(
                context, "if.next", mainFunction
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
            context, "while.condition", mainFunction
        );

        auto* bodyBlock = llvm::BasicBlock::Create(
            context, "while.body", mainFunction
        );

        auto* exitBlock = llvm::BasicBlock::Create(
            context, "while.end", mainFunction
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
        if (checkWord("int") || checkWord("bool") || checkWord("string")) {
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
            context, "for.condition", mainFunction
        );

        auto* bodyBlock = llvm::BasicBlock::Create(
            context, "for.body", mainFunction
        );

        auto* incrementBlock = llvm::BasicBlock::Create(
            context, "for.increment", mainFunction
        );

        auto* exitBlock = llvm::BasicBlock::Create(
            context, "for.end", mainFunction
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

    void parseStatement() {
        if (checkWord("int") || checkWord("bool") || checkWord("string")) {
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
        scopes.emplace_back();

        auto* printfType = llvm::FunctionType::get(
            intType,
            {llvm::PointerType::getUnqual(context)},
            true);

        printfFunction = llvm::Function::Create(
            printfType, llvm::Function::ExternalLinkage, "printf", module);

        parseBlockContents();
        expect(TokenType::RightBrace, "Expected '}'");

        if (!builder.GetInsertBlock()->hasTerminator())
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
        std::cerr << "LoveC Native Compiler 0.3.0\n"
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
