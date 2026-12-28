#pragma once

#include "parser.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>

namespace lovec1 {

class CodeGenerator {
public:
    explicit CodeGenerator(std::string moduleName = "LoveC");

    bool generate(const Node& program);
    std::string ir() const;
    bool writeIR(const std::string& path) const;

    const std::vector<std::string>& errors() const;

private:
    struct VariableInfo {
        llvm::AllocaInst* storage;
        std::string type;
    };

    using Scope = std::unordered_map<std::string, VariableInfo>;

    llvm::LLVMContext context;
    std::unique_ptr<llvm::Module> module;
    llvm::IRBuilder<> builder;

    std::unordered_map<std::string, llvm::Function*> functions;
    std::unordered_map<std::string, std::string> functionReturnTypes;
    std::unordered_map<std::string, std::vector<std::string>> functionParameterTypes;
    std::vector<Scope> scopes;

    // Each entry stores {continue target, break target}.
    std::vector<std::pair<llvm::BasicBlock*, llvm::BasicBlock*>> loopTargets;

    llvm::Function* currentFunction = nullptr;
    llvm::FunctionCallee printfFunction;
    llvm::FunctionCallee scanfFunction;
    llvm::FunctionCallee exitFunction;
    llvm::Function* runtimeExitFunction = nullptr;
    llvm::FunctionCallee mallocFunction;
    llvm::FunctionCallee freeFunction;
    llvm::FunctionCallee abortFunction;
    llvm::FunctionCallee getrandomFunction;
    llvm::FunctionCallee arc4randomBufFunction;
    llvm::FunctionCallee bcryptGenRandomFunction;
    bool useArc4Random = false;
    bool useBCryptRandom = false;

    llvm::GlobalVariable* allocationListHead = nullptr;
    llvm::StructType* allocationNodeType = nullptr;
    llvm::Function* cleanupFunction = nullptr;

    std::vector<std::string> diagnostics;

    void report(const std::string& message);
    llvm::Type* llvmType(const std::string& type);
    llvm::AllocaInst* createEntryAlloca(
        llvm::Type* type,
        const std::string& name
    );

    bool declareFunctions(const Node& program);
    bool initializeMemoryManager();
    void registerAllocation(llvm::Value* buffer);
    llvm::Value* allocateMemory(
        llvm::Value* size, const std::string& name
    );
    bool generateFunction(const Node& function);
    bool generateStatements(const std::vector<Node>& statements);
    bool generateStatement(const Node& node);

    llvm::Value* generateExpression(
        const Node& node,
        const std::string& expectedType = {}
    );
    llvm::Value* generateBinary(const Node& node);
    llvm::Value* generateCall(const Node& node);

    llvm::StructType* getArrayType();
    std::string arrayElementTypeForExpression(const Node& node);
    llvm::Value* generateArrayLiteral(
        const Node& node,
        const std::string& expectedType = {}
    );
    llvm::Value* generateIndex(const Node& node);
    llvm::Value* generateArrayElementPointer(
        llvm::Value* arrayValue,
        llvm::Value* index,
        llvm::Type* elementType
    );
    bool generateIndexAssignment(const Node& node);
    bool generateForEach(const Node& node);

    llvm::Value* findVariable(const std::string& name);
    VariableInfo* findVariableInfo(const std::string& name);

    void pushScope();
    void popScope();

    bool isTerminated() const;
};

}
