#include "codegen.hpp"
#include "semantic.hpp"

#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include <llvm/MC/TargetRegistry.h>
#include <llvm/TargetParser/Host.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/TargetParser/Triple.h>

#include <optional>
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/GlobalVariable.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/raw_ostream.h>

namespace lovec1 {

CodeGenerator::CodeGenerator(std::string moduleName)
    : module(std::make_unique<llvm::Module>(moduleName, context)),
      builder(context) {}

void CodeGenerator::report(const std::string& message) {
    diagnostics.push_back(message);
}

const std::vector<std::string>& CodeGenerator::errors() const {
    return diagnostics;
}

llvm::Type* CodeGenerator::llvmType(const std::string& type) {
    if (type == "int")
        return llvm::Type::getInt64Ty(context);
    if (type == "float")
        return llvm::Type::getDoubleTy(context);
    if (type == "bool")
        return llvm::Type::getInt1Ty(context);
    if (type == "string")
        return llvm::PointerType::getUnqual(context);

    if (type == "array<int>" ||
        type == "array<float>" ||
        type == "array<bool>" ||
        type == "array<string>") {
        return getArrayType();
    }

    report("Unsupported LoveC type: " + type);
    return nullptr;
}

llvm::AllocaInst* CodeGenerator::createEntryAlloca(
    llvm::Type* type,
    const std::string& name
) {
    llvm::IRBuilder<> entryBuilder(
        &currentFunction->getEntryBlock(),
        currentFunction->getEntryBlock().begin()
    );

    return entryBuilder.CreateAlloca(type, nullptr, name);
}

void CodeGenerator::pushScope() {
    scopes.emplace_back();
}

void CodeGenerator::popScope() {
    if (!scopes.empty())
        scopes.pop_back();
}

CodeGenerator::VariableInfo* CodeGenerator::findVariableInfo(
    const std::string& name
) {
    for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
        auto found = scope->find(name);
        if (found != scope->end())
            return &found->second;
    }
    return nullptr;
}

llvm::Value* CodeGenerator::findVariable(const std::string& name) {
    VariableInfo* info = findVariableInfo(name);

    if (!info) {
        report("Unknown variable during code generation: " + name);
        return nullptr;
    }

    return builder.CreateLoad(
        info->storage->getAllocatedType(),
        info->storage,
        name + ".value"
    );
}

bool CodeGenerator::declareFunctions(const Node& program) {
    for (const Node& node : program.children) {
        if (node.type != NodeType::Function)
            continue;

        if (functions.count(node.name)) {
            report("Duplicate function: " + node.name);
            continue;
        }

        llvm::Type* returnType = llvmType(node.returnType);
        if (!returnType)
            continue;

        std::vector<llvm::Type*> parameterTypes;

        for (const auto& parameter : node.parameters) {
            llvm::Type* type = llvmType(parameter.second);
            if (!type)
                break;
            parameterTypes.push_back(type);
        }

        if (parameterTypes.size() != node.parameters.size())
            continue;

        auto* functionType = llvm::FunctionType::get(
            returnType,
            parameterTypes,
            false
        );

        llvm::Function* function = llvm::Function::Create(
            functionType,
            llvm::Function::ExternalLinkage,
            node.name,
            module.get()
        );

        functions[node.name] = function;
        functionReturnTypes[node.name] = node.returnType;

        std::vector<std::string> parameterTypeNames;
        for (const auto& parameter : node.parameters)
            parameterTypeNames.push_back(parameter.second);

        functionParameterTypes[node.name] =
            std::move(parameterTypeNames);
    }

    return diagnostics.empty();
}


bool CodeGenerator::initializeMemoryManager() {
    auto* pointerType = llvm::PointerType::getUnqual(context);
    auto* sizeType = llvm::Type::getInt64Ty(context);
    auto* voidType = llvm::Type::getVoidTy(context);

    mallocFunction = module->getOrInsertFunction(
        "malloc",
        llvm::FunctionType::get(
            pointerType, {sizeType}, false
        )
    );

    freeFunction = module->getOrInsertFunction(
        "free",
        llvm::FunctionType::get(
            voidType, {pointerType}, false
        )
    );

    abortFunction = module->getOrInsertFunction(
        "abort",
        llvm::FunctionType::get(voidType, false)
    );

    allocationNodeType = llvm::StructType::get(
        context, {pointerType, pointerType}
    );

    allocationListHead = module->getNamedGlobal("lovec_allocations");

    if (!allocationListHead) {
        allocationListHead = new llvm::GlobalVariable(
            *module,
            pointerType,
            false,
            llvm::GlobalValue::InternalLinkage,
            llvm::ConstantPointerNull::get(pointerType),
            "lovec_allocations"
        );
    } else {
        allocationListHead->setInitializer(
            llvm::ConstantPointerNull::get(pointerType)
        );
    }

    auto* cleanupType = llvm::FunctionType::get(
        voidType, false
    );

    cleanupFunction = llvm::Function::Create(
        cleanupType,
        llvm::Function::InternalLinkage,
        "lovec_cleanup",
        module.get()
    );

    llvm::BasicBlock* entry = llvm::BasicBlock::Create(
        context, "entry", cleanupFunction
    );

    llvm::BasicBlock* loop = llvm::BasicBlock::Create(
        context, "cleanup.loop", cleanupFunction
    );

    llvm::BasicBlock* body = llvm::BasicBlock::Create(
        context, "cleanup.body", cleanupFunction
    );

    llvm::BasicBlock* done = llvm::BasicBlock::Create(
        context, "cleanup.done", cleanupFunction
    );

    llvm::IRBuilder<> cleanupBuilder(entry);

    llvm::Value* initialHead = cleanupBuilder.CreateLoad(
        pointerType, allocationListHead, "initial.head"
    );

    cleanupBuilder.CreateBr(loop);

    cleanupBuilder.SetInsertPoint(loop);

    auto* current = cleanupBuilder.CreatePHI(
        pointerType, 2, "current.node"
    );

    current->addIncoming(initialHead, entry);

    llvm::Value* isNotNull = cleanupBuilder.CreateICmpNE(
        current,
        llvm::ConstantPointerNull::get(pointerType),
        "has.allocation"
    );

    cleanupBuilder.CreateCondBr(isNotNull, body, done);

    cleanupBuilder.SetInsertPoint(body);

    llvm::Value* bufferAddress = cleanupBuilder.CreateStructGEP(
        allocationNodeType, current, 0
    );

    llvm::Value* nextAddress = cleanupBuilder.CreateStructGEP(
        allocationNodeType, current, 1
    );

    llvm::Value* buffer = cleanupBuilder.CreateLoad(
        pointerType, bufferAddress, "buffer"
    );

    llvm::Value* next = cleanupBuilder.CreateLoad(
        pointerType, nextAddress, "next"
    );

    cleanupBuilder.CreateCall(freeFunction, {buffer});
    cleanupBuilder.CreateCall(freeFunction, {current});
    cleanupBuilder.CreateBr(loop);

    current->addIncoming(next, body);

    cleanupBuilder.SetInsertPoint(done);

    // Reset the allocation list so cleanup is safe to call again.
    cleanupBuilder.CreateStore(
        llvm::ConstantPointerNull::get(pointerType),
        allocationListHead
    );

    cleanupBuilder.CreateRetVoid();

    auto* int32Type = llvm::Type::getInt32Ty(context);
    exitFunction = module->getOrInsertFunction(
        "exit",
        llvm::FunctionType::get(voidType, {int32Type}, false)
    );

    runtimeExitFunction = llvm::Function::Create(
        llvm::FunctionType::get(voidType, {int32Type}, false),
        llvm::Function::InternalLinkage,
        "lovec_runtime_exit",
        module.get()
    );

    auto* runtimeEntry = llvm::BasicBlock::Create(
        context, "entry", runtimeExitFunction
    );

    llvm::IRBuilder<> runtimeBuilder(runtimeEntry);
    llvm::Value* exitCode =
        runtimeExitFunction->getArg(0);

    runtimeBuilder.CreateCall(cleanupFunction);
    runtimeBuilder.CreateCall(exitFunction, {exitCode});
    runtimeBuilder.CreateUnreachable();

    return true;
}

llvm::Value* CodeGenerator::allocateMemory(
    llvm::Value* size,
    const std::string& name
) {
    llvm::Value* allocation = builder.CreateCall(
        mallocFunction, {size}, name
    );

    auto* failure = llvm::BasicBlock::Create(
        context, name + ".failure", currentFunction
    );

    auto* success = llvm::BasicBlock::Create(
        context, name + ".success", currentFunction
    );

    llvm::Value* isNull = builder.CreateICmpEQ(
        allocation,
        llvm::ConstantPointerNull::get(
            llvm::PointerType::getUnqual(context)
        ),
        name + ".isnull"
    );

    builder.CreateCondBr(isNull, failure, success);

    builder.SetInsertPoint(failure);
    builder.CreateCall(abortFunction);
    builder.CreateUnreachable();

    builder.SetInsertPoint(success);
    return allocation;
}

void CodeGenerator::registerAllocation(llvm::Value* buffer) {
    auto* pointerType = llvm::PointerType::getUnqual(context);
    auto* sizeType = llvm::Type::getInt64Ty(context);

    const auto nodeSize =
        module->getDataLayout()
            .getTypeAllocSize(allocationNodeType)
            .getFixedValue();

    // Allocate the tracking node separately so the original buffer
    // can be released if tracking-node allocation fails.
    llvm::Value* node = builder.CreateCall(
        mallocFunction,
        {llvm::ConstantInt::get(sizeType, nodeSize)},
        "allocation.node"
    );

    auto* failure = llvm::BasicBlock::Create(
        context, "allocation.node.failure", currentFunction
    );

    auto* success = llvm::BasicBlock::Create(
        context, "allocation.node.success", currentFunction
    );

    llvm::Value* isNull = builder.CreateICmpEQ(
        node,
        llvm::ConstantPointerNull::get(pointerType),
        "allocation.node.isnull"
    );

    builder.CreateCondBr(isNull, failure, success);

    builder.SetInsertPoint(failure);
    builder.CreateCall(freeFunction, {buffer});
    builder.CreateCall(abortFunction);
    builder.CreateUnreachable();

    builder.SetInsertPoint(success);

    llvm::Value* bufferAddress = builder.CreateStructGEP(
        allocationNodeType, node, 0
    );

    llvm::Value* nextAddress = builder.CreateStructGEP(
        allocationNodeType, node, 1
    );

    llvm::Value* previousHead = builder.CreateLoad(
        pointerType, allocationListHead, "previous.head"
    );

    builder.CreateStore(buffer, bufferAddress);
    builder.CreateStore(previousHead, nextAddress);
    builder.CreateStore(node, allocationListHead);
}

bool CodeGenerator::generate(const Node& program) {
    diagnostics.clear();
    functions.clear();
    scopes.clear();
    module->getFunctionList().clear();

    if (program.type != NodeType::Program) {
        report("Expected a LoveC program AST.");
        return false;
    }

    // Configure LLVM for the host machine.
    if (llvm::InitializeNativeTarget()) {
        report("Could not initialize the native LLVM target.");
        return false;
    }

    const std::string targetTriple =
        llvm::sys::getDefaultTargetTriple();

    const llvm::Triple triple(targetTriple);

    std::string targetError;

    const llvm::Target* target =
        llvm::TargetRegistry::lookupTarget(
            triple,
            targetError
        );

    if (!target) {
        report("Could not find LLVM target: " + targetError);
        return false;
    }

    llvm::TargetOptions targetOptions;

    std::unique_ptr<llvm::TargetMachine> targetMachine(
        target->createTargetMachine(
            triple,
            "generic",
            "",
            targetOptions,
            std::nullopt
        )
    );

    if (!targetMachine) {
        report("Could not create the native LLVM target machine.");
        return false;
    }

    module->setTargetTriple(triple);
    module->setDataLayout(targetMachine->createDataLayout());

    SemanticAnalyzer semantic;
    if (!semantic.analyze(program)) {
        for (const auto& error : semantic.errors())
            report("Semantic error: " + error);
        return false;
    }

    if (!initializeMemoryManager())
        return false;

    auto* pointerType = llvm::PointerType::getUnqual(context);
    auto* printfType = llvm::FunctionType::get(
        llvm::Type::getInt32Ty(context),
        {pointerType},
        true
    );

    printfFunction = module->getOrInsertFunction("printf", printfType);

    auto* scanfType = llvm::FunctionType::get(
        llvm::Type::getInt32Ty(context), {pointerType}, true
    );
    scanfFunction = module->getOrInsertFunction("scanf", scanfType);

    auto* int32Type = llvm::Type::getInt32Ty(context);
    auto* int64Type = llvm::Type::getInt64Ty(context);

    useArc4Random = triple.isOSDarwin();
    useBCryptRandom = triple.isOSWindows();

    if (useArc4Random) {
        // macOS arc4random_buf(void*, size_t) -> void.
        arc4randomBufFunction = module->getOrInsertFunction(
            "arc4random_buf",
            llvm::FunctionType::get(
                llvm::Type::getVoidTy(context),
                {pointerType, int64Type},
                false
            )
        );
    } else if (useBCryptRandom) {
        // Windows BCryptGenRandom(NULL, buffer, length, system RNG).
        bcryptGenRandomFunction = module->getOrInsertFunction(
            "BCryptGenRandom",
            llvm::FunctionType::get(
                int32Type,
                {pointerType, pointerType, int32Type, int32Type},
                false
            )
        );
    } else {
        // Linux getrandom(void*, size_t, unsigned int) -> ssize_t.
        getrandomFunction = module->getOrInsertFunction(
            "getrandom",
            llvm::FunctionType::get(
                int64Type,
                {pointerType, int64Type, int32Type},
                false
            )
        );
    }

    if (!declareFunctions(program))
        return false;

    for (const Node& node : program.children) {
        if (node.type == NodeType::Function)
            generateFunction(node);
    }

    if (!diagnostics.empty())
        return false;

    std::string verification;
    llvm::raw_string_ostream stream(verification);

    if (llvm::verifyModule(*module, &stream)) {
        stream.flush();
        report("LLVM verification failed:\n" + verification);
        return false;
    }

    return true;
}

bool CodeGenerator::generateFunction(const Node& node) {
    auto found = functions.find(node.name);
    if (found == functions.end()) {
        report("Function was not registered: " + node.name);
        return false;
    }

    currentFunction = found->second;

    auto* entry = llvm::BasicBlock::Create(
        context,
        "entry",
        currentFunction
    );

    builder.SetInsertPoint(entry);
    pushScope();

    std::size_t index = 0;

    for (llvm::Argument& argument : currentFunction->args()) {
        const auto& parameter = node.parameters[index];
        argument.setName(parameter.first);

        llvm::AllocaInst* storage = createEntryAlloca(
            argument.getType(),
            parameter.first
        );

        builder.CreateStore(&argument, storage);

        scopes.back()[parameter.first] = {
            storage,
            parameter.second
        };

        ++index;
    }

    generateStatements(node.children);

    if (!isTerminated()) {
        report(
            "Function '" + node.name +
            "' can reach its end without love_return."
        );
        builder.CreateUnreachable();
    }

    popScope();
    currentFunction = nullptr;
    return diagnostics.empty();
}

bool CodeGenerator::isTerminated() const {
    llvm::BasicBlock* block = builder.GetInsertBlock();

    return block &&
           !block->empty() &&
           block->back().isTerminator();
}

bool CodeGenerator::generateStatements(
    const std::vector<Node>& statements
) {
    for (const Node& node : statements) {
        if (isTerminated())
            break;

        if (!generateStatement(node))
            return false;
    }

    return diagnostics.empty();
}

bool CodeGenerator::generateStatement(const Node& node) {
    switch (node.type) {
        case NodeType::Import:
            return true;

        case NodeType::Variable: {
            if (node.children.empty()) {
                report("Variable has no initializer: " + node.name);
                return false;
            }

            llvm::Value* value = nullptr;

            if (node.children[0].type == NodeType::ArrayLiteral) {
                value = generateArrayLiteral(
                    node.children[0], node.returnType
                );
            } else {
                value = generateExpression(node.children[0]);
            }

            if (!value)
                return false;

            llvm::Type* type = value->getType();
            llvm::AllocaInst* storage =
                createEntryAlloca(type, node.name);

            builder.CreateStore(value, storage);

            std::string typeName = node.returnType;
            if (typeName.empty()) {
                if (type->isIntegerTy(64))
                    typeName = "int";
                else if (type->isDoubleTy())
                    typeName = "float";
                else if (type->isIntegerTy(1))
                    typeName = "bool";
                else if (type->isPointerTy())
                    typeName = "string";
                else if (type == getArrayType())
                    typeName = "array<" +
                        arrayElementTypeForExpression(node.children[0]) +
                        ">";
            }

            scopes.back()[node.name] = {storage, typeName};
            return true;
        }

        case NodeType::Assignment: {
            if (node.children.empty()) {
                report("Assignment has no value: " + node.name);
                return false;
            }

            VariableInfo* variable = findVariableInfo(node.name);
            if (!variable) {
                report("Unknown variable: " + node.name);
                return false;
            }

            llvm::Value* value =
                generateExpression(node.children[0], variable->type);
            if (!value)
                return false;

            if (value->getType() != variable->storage->getAllocatedType()) {
                report("Assignment type mismatch: " + node.name);
                return false;
            }

            builder.CreateStore(value, variable->storage);
            return true;
        }

        case NodeType::IndexAssignment:
            return generateIndexAssignment(node);

        case NodeType::Input: {
            VariableInfo* variable = findVariableInfo(node.name);

            if (!variable) {
                report("Invalid input target: " + node.name);
                return false;
            }

            std::string formatString;
            std::string errorMessage;

            if (variable->type == "int") {
                formatString = "%lld";
                errorMessage = "Invalid integer input.\n";
            } else if (variable->type == "float") {
                formatString = "%lf";
                errorMessage = "Invalid float input.\n";
            } else if (variable->type == "string") {
                formatString = "%ms";
                errorMessage = "Invalid string input.\n";
            } else {
                report("love_read does not support type '" +
                       variable->type + "' for variable '" +
                       node.name + "'.");
                return false;
            }

            llvm::Value* format =
                builder.CreateGlobalString(formatString);

            llvm::Value* result = builder.CreateCall(
                scanfFunction,
                {format, variable->storage},
                "input.result"
            );

            llvm::Value* valid = builder.CreateICmpEQ(
                result,
                llvm::ConstantInt::get(
                    llvm::Type::getInt32Ty(context), 1
                ),
                "input.valid"
            );

            auto* validBlock = llvm::BasicBlock::Create(
                context, "input.valid", currentFunction
            );

            auto* invalidBlock = llvm::BasicBlock::Create(
                context, "input.invalid", currentFunction
            );

            builder.CreateCondBr(valid, validBlock, invalidBlock);

            builder.SetInsertPoint(invalidBlock);

            llvm::Value* message =
                builder.CreateGlobalString(errorMessage);

            builder.CreateCall(printfFunction, {message});

            builder.CreateCall(
                runtimeExitFunction,
                {llvm::ConstantInt::get(
                    llvm::Type::getInt32Ty(context), 1
                )}
            );

            builder.CreateUnreachable();

            builder.SetInsertPoint(validBlock);

            if (variable->type == "string") {
                llvm::Value* inputValue = builder.CreateLoad(
                    variable->storage->getAllocatedType(),
                    variable->storage,
                    "input.string"
                );

                registerAllocation(inputValue);
            }

            return true;
        }

        case NodeType::Output: {
            if (node.children.empty()) {
                report("love_say requires a value.");
                return false;
            }

            llvm::Value* value = generateExpression(node.children[0]);
            if (!value)
                return false;

            std::string format;

            if (value->getType()->isIntegerTy(64)) {
                format = "%lld\n";
            } else if (value->getType()->isDoubleTy()) {
                format = "%.15g\n";
            } else if (value->getType()->isIntegerTy(1)) {
                format = "%d\n";
                value = builder.CreateZExt(
                    value,
                    llvm::Type::getInt32Ty(context)
                );
            } else if (value->getType()->isPointerTy()) {
                format = "%s\n";
            } else {
                report("Unsupported value type in love_say.");
                return false;
            }

            llvm::Value* formatValue =
                builder.CreateGlobalString(format);

            builder.CreateCall(printfFunction, {formatValue, value});
            return true;
        }

        case NodeType::Return: {
            if (node.children.empty()) {
                report("love_return requires a value.");
                return false;
            }

            std::string expectedReturnType;

            if (currentFunction) {
                auto returnType = functionReturnTypes.find(
                    currentFunction->getName().str()
                );

                if (returnType == functionReturnTypes.end()) {
                    report("Missing return type information for function.");
                    return false;
                }

                expectedReturnType = returnType->second;
            }

            llvm::Value* value = generateExpression(
                node.children[0],
                expectedReturnType
            );

            if (!value)
                return false;

            if (currentFunction &&
                currentFunction->getName() == "main") {
                builder.CreateCall(cleanupFunction);
            }

            builder.CreateRet(value);
            return true;
        }

        case NodeType::Call:
            return generateCall(node) != nullptr;

        case NodeType::Condition: {
            if (node.children.size() < 2) {
                report("Invalid condition AST.");
                return false;
            }

            llvm::Value* condition =
                generateExpression(node.children[0]);

            if (!condition || !condition->getType()->isIntegerTy(1)) {
                report("Condition must produce a boolean.");
                return false;
            }

            auto* thenBlock = llvm::BasicBlock::Create(
                context, "if.then", currentFunction
            );

            auto* elseBlock = llvm::BasicBlock::Create(
                context, "if.else", currentFunction
            );

            auto* mergeBlock = llvm::BasicBlock::Create(
                context, "if.end", currentFunction
            );

            builder.CreateCondBr(condition, thenBlock, elseBlock);

            builder.SetInsertPoint(thenBlock);
            pushScope();
            generateStatements(node.children[1].children);
            popScope();

            bool thenTerminated = isTerminated();
            if (!thenTerminated)
                builder.CreateBr(mergeBlock);

            builder.SetInsertPoint(elseBlock);

            if (node.children.size() >= 3) {
                pushScope();
                generateStatements(node.children[2].children);
                popScope();
            }

            bool elseTerminated = isTerminated();
            if (!elseTerminated)
                builder.CreateBr(mergeBlock);

            builder.SetInsertPoint(mergeBlock);

            if (thenTerminated && elseTerminated)
                builder.CreateUnreachable();

            return true;
        }

        case NodeType::WhileLoop: {
            if (node.children.empty()) {
                report("Invalid while-loop AST.");
                return false;
            }

            auto* conditionBlock = llvm::BasicBlock::Create(
                context, "while.condition", currentFunction
            );

            auto* bodyBlock = llvm::BasicBlock::Create(
                context, "while.body", currentFunction
            );

            auto* afterBlock = llvm::BasicBlock::Create(
                context, "while.end", currentFunction
            );

            builder.CreateBr(conditionBlock);
            builder.SetInsertPoint(conditionBlock);

            llvm::Value* condition =
                generateExpression(node.children[0]);

            if (!condition || !condition->getType()->isIntegerTy(1)) {
                report("While condition must be boolean.");
                builder.CreateBr(afterBlock);
                builder.SetInsertPoint(afterBlock);
                return false;
            }

            builder.CreateCondBr(condition, bodyBlock, afterBlock);

            builder.SetInsertPoint(bodyBlock);
            pushScope();

            loopTargets.emplace_back(conditionBlock, afterBlock);

            std::vector<Node> body(
                node.children.begin() + 1,
                node.children.end()
            );

            generateStatements(body);

            loopTargets.pop_back();
            popScope();

            if (!isTerminated())
                builder.CreateBr(conditionBlock);

            builder.SetInsertPoint(afterBlock);
            return true;
        }

        case NodeType::ForEach:
            return generateForEach(node);

        case NodeType::Break:
            if (loopTargets.empty()) {
                report("love_break used outside a loop.");
                return false;
            }

            builder.CreateBr(loopTargets.back().second);
            return true;

        case NodeType::Continue:
            if (loopTargets.empty()) {
                report("love_continue used outside a loop.");
                return false;
            }

            builder.CreateBr(loopTargets.back().first);
            return true;

        case NodeType::Program:
            pushScope();
            generateStatements(node.children);
            popScope();
            return true;

        default:
            report("Unsupported statement in LLVM backend.");
            return false;
    }
}



std::string CodeGenerator::arrayElementTypeForExpression(
    const Node& node
) {
    if (node.type == NodeType::Identifier) {
        VariableInfo* variable = findVariableInfo(node.name);
        if (!variable)
            return "";

        const std::string& type = variable->type;
        if (type.size() > 7 &&
            type.compare(0, 6, "array<") == 0 &&
            type.back() == '>') {
            return type.substr(6, type.size() - 7);
        }

        return "";
    }

    if (node.type == NodeType::ArrayLiteral) {
        if (node.children.empty())
            return "";

        return arrayElementTypeForExpression(node.children.front());
    }

    if (node.type == NodeType::Index &&
        !node.children.empty()) {
        return arrayElementTypeForExpression(node.children[0]);
    }

    if (node.type == NodeType::Call) {
        auto found = functionReturnTypes.find(node.name);
        if (found != functionReturnTypes.end() &&
            found->second.compare(0, 6, "array<") == 0) {
            return found->second.substr(
                6, found->second.size() - 7
            );
        }
        return "";
    }

    if (node.type == NodeType::Literal)
        return node.literalType;

    if (node.type == NodeType::Unary &&
        !node.children.empty()) {
        return node.operation == "!"
            ? "bool"
            : arrayElementTypeForExpression(node.children[0]);
    }

    if (node.type == NodeType::Binary &&
        node.children.size() == 2) {
        const std::string& op = node.operation;

        if (op == "==" || op == "!=" ||
            op == "<" || op == "<=" ||
            op == ">" || op == ">=" ||
            op == "&&" || op == "||") {
            return "bool";
        }

        std::string left =
            arrayElementTypeForExpression(node.children[0]);
        std::string right =
            arrayElementTypeForExpression(node.children[1]);

        if (left == "string" && right == "string" && op == "+")
            return "string";

        if (left == "float" || right == "float")
            return "float";

        if (left == "int" && right == "int")
            return "int";
    }

    return "";
}

llvm::StructType* CodeGenerator::getArrayType() {
    auto* pointerType = llvm::PointerType::getUnqual(context);
    auto* int64Type = llvm::Type::getInt64Ty(context);

    return llvm::StructType::get(
        context,
        {pointerType, int64Type}
    );
}

llvm::Value* CodeGenerator::generateArrayLiteral(
    const Node& node,
    const std::string& expectedType
) {
    std::string elementType;

    if (!expectedType.empty()) {
        if (expectedType.size() <= 7 ||
            expectedType.compare(0, 6, "array<") != 0 ||
            expectedType.back() != '>') {
            report("Invalid expected array type: " + expectedType);
            return nullptr;
        }

        elementType = expectedType.substr(
            6, expectedType.size() - 7
        );
    } else if (!node.children.empty()) {
        elementType =
            arrayElementTypeForExpression(node.children.front());
    }

    if (elementType != "int" &&
        elementType != "float" &&
        elementType != "bool" &&
        elementType != "string") {
        report("Cannot determine a supported array element type.");
        return nullptr;
    }

    llvm::Type* storageType = llvmType(elementType);
    if (!storageType)
        return nullptr;

    std::vector<llvm::Value*> elements;
    elements.reserve(node.children.size());

    for (const Node& child : node.children) {
        llvm::Value* value = generateExpression(child);
        if (!value)
            return nullptr;

        if (value->getType() != storageType) {
            report("Array elements must all have type " + elementType + ".");
            return nullptr;
        }

        elements.push_back(value);
    }

    auto* int64Type = llvm::Type::getInt64Ty(context);
    const std::uint64_t count =
        static_cast<std::uint64_t>(elements.size());

    llvm::Value* buffer = llvm::ConstantPointerNull::get(
        llvm::PointerType::getUnqual(context)
    );

    if (count != 0) {
        const std::uint64_t elementSize =
            module->getDataLayout()
                .getTypeAllocSize(storageType)
                .getFixedValue();

        if (elementSize == 0 ||
            count > UINT64_MAX / elementSize) {
            report("Array is too large.");
            return nullptr;
        }

        llvm::Value* allocationSize = llvm::ConstantInt::get(
            int64Type,
            count * elementSize
        );

        buffer = allocateMemory(allocationSize, "array.buffer");
        if (!buffer)
            return nullptr;

        for (std::uint64_t i = 0; i < count; ++i) {
            llvm::Value* position = llvm::ConstantInt::get(
                int64Type, i
            );

            llvm::Value* elementPointer = builder.CreateInBoundsGEP(
                storageType,
                buffer,
                position,
                "array.element.pointer"
            );

            builder.CreateStore(elements[i], elementPointer);
        }

        registerAllocation(buffer);
    }

    llvm::Value* result = llvm::UndefValue::get(getArrayType());

    result = builder.CreateInsertValue(
        result, buffer, {0}, "array.with.data"
    );

    result = builder.CreateInsertValue(
        result,
        llvm::ConstantInt::get(int64Type, count),
        {1},
        "array.value"
    );

    return result;
}

llvm::Value* CodeGenerator::generateArrayElementPointer(
    llvm::Value* arrayValue,
    llvm::Value* index,
    llvm::Type* elementType
) {
    if (!arrayValue || arrayValue->getType() != getArrayType()) {
        report("Indexing requires an array.");
        return nullptr;
    }

    auto* int64Type = llvm::Type::getInt64Ty(context);

    if (!index || index->getType() != int64Type) {
        report("Array index must be an integer.");
        return nullptr;
    }

    if (!elementType) {
        report("Could not determine array element storage type.");
        return nullptr;
    }

    llvm::Value* data = builder.CreateExtractValue(
        arrayValue, 0, "array.data"
    );

    llvm::Value* length = builder.CreateExtractValue(
        arrayValue, 1, "array.length"
    );

    llvm::Value* negative = builder.CreateICmpSLT(
        index,
        llvm::ConstantInt::get(int64Type, 0),
        "index.negative"
    );

    llvm::Value* tooLarge = builder.CreateICmpUGE(
        index, length, "index.too.large"
    );

    llvm::Value* invalid = builder.CreateOr(
        negative, tooLarge, "index.invalid"
    );

    llvm::Function* function =
        builder.GetInsertBlock()->getParent();

    auto* failureBlock = llvm::BasicBlock::Create(
        context, "array.bounds.failure", function
    );

    auto* successBlock = llvm::BasicBlock::Create(
        context, "array.bounds.success", function
    );

    builder.CreateCondBr(invalid, failureBlock, successBlock);

    builder.SetInsertPoint(failureBlock);
    builder.CreateCall(abortFunction);
    builder.CreateUnreachable();

    builder.SetInsertPoint(successBlock);

    return builder.CreateInBoundsGEP(
        elementType, data, index, "array.element.pointer"
    );
}

llvm::Value* CodeGenerator::generateIndex(const Node& node) {
    if (node.children.size() != 2) {
        report("Invalid array index expression.");
        return nullptr;
    }

    std::string elementType =
        arrayElementTypeForExpression(node.children[0]);

    if (elementType.empty()) {
        report("Could not determine indexed array element type.");
        return nullptr;
    }

    llvm::Type* storageType = llvmType(elementType);
    if (!storageType)
        return nullptr;

    llvm::Value* arrayValue =
        generateExpression(node.children[0]);
    if (!arrayValue)
        return nullptr;

    llvm::Value* index =
        generateExpression(node.children[1]);
    if (!index)
        return nullptr;

    llvm::Value* elementPointer =
        generateArrayElementPointer(arrayValue, index, storageType);
    if (!elementPointer)
        return nullptr;

    return builder.CreateLoad(
        storageType, elementPointer, "array.element"
    );
}

bool CodeGenerator::generateIndexAssignment(const Node& node) {
    if (node.children.size() != 2) {
        report("Invalid indexed assignment.");
        return false;
    }

    VariableInfo* variable = findVariableInfo(node.name);
    if (!variable) {
        report("Indexed assignment requires an array: " + node.name);
        return false;
    }

    std::string elementType =
        variable->type.size() > 7
            ? variable->type.substr(6, variable->type.size() - 7)
            : "";

    if (elementType != "int" &&
        elementType != "float" &&
        elementType != "bool" &&
        elementType != "string") {
        report("Indexed assignment requires a supported array: " + node.name);
        return false;
    }

    llvm::Type* storageType = llvmType(elementType);
    if (!storageType)
        return false;

    llvm::Value* arrayValue = builder.CreateLoad(
        variable->storage->getAllocatedType(),
        variable->storage,
        "array.assignment.value"
    );

    llvm::Value* index = generateExpression(node.children[0]);
    if (!index)
        return false;

    llvm::Value* value = generateExpression(node.children[1]);
    if (!value)
        return false;

    if (value->getType() != storageType) {
        report("Array assignment value must have type " + elementType + ".");
        return false;
    }

    llvm::Value* elementPointer =
        generateArrayElementPointer(arrayValue, index, storageType);
    if (!elementPointer)
        return false;

    builder.CreateStore(value, elementPointer);
    return true;
}

bool CodeGenerator::generateForEach(const Node& node) {
    if (node.children.empty()) {
        report("Invalid love_for AST.");
        return false;
    }

    std::string elementType =
        arrayElementTypeForExpression(node.children[0]);

    if (elementType.empty()) {
        report("Could not determine love_for array element type.");
        return false;
    }

    llvm::Type* storageType = llvmType(elementType);
    if (!storageType)
        return false;

    llvm::Value* arrayValue =
        generateExpression(node.children[0]);
    if (!arrayValue)
        return false;

    if (arrayValue->getType() != getArrayType()) {
        report("love_for requires an array.");
        return false;
    }

    auto* int64Type = llvm::Type::getInt64Ty(context);

    llvm::Value* data = builder.CreateExtractValue(
        arrayValue, 0, "foreach.data"
    );

    llvm::Value* length = builder.CreateExtractValue(
        arrayValue, 1, "foreach.length"
    );

    llvm::AllocaInst* indexStorage = createEntryAlloca(
        int64Type, "foreach.index"
    );

    llvm::AllocaInst* variableStorage = createEntryAlloca(
        storageType, node.name
    );

    builder.CreateStore(
        llvm::ConstantInt::get(int64Type, 0), indexStorage
    );

    auto* conditionBlock = llvm::BasicBlock::Create(
        context, "foreach.condition", currentFunction
    );
    auto* bodyBlock = llvm::BasicBlock::Create(
        context, "foreach.body", currentFunction
    );
    auto* incrementBlock = llvm::BasicBlock::Create(
        context, "foreach.increment", currentFunction
    );
    auto* afterBlock = llvm::BasicBlock::Create(
        context, "foreach.end", currentFunction
    );

    builder.CreateBr(conditionBlock);
    builder.SetInsertPoint(conditionBlock);

    llvm::Value* currentIndex = builder.CreateLoad(
        int64Type, indexStorage, "foreach.current.index"
    );

    llvm::Value* hasNext = builder.CreateICmpULT(
        currentIndex, length, "foreach.has.next"
    );

    builder.CreateCondBr(hasNext, bodyBlock, afterBlock);

    builder.SetInsertPoint(bodyBlock);

    llvm::Value* elementPointer = builder.CreateInBoundsGEP(
        storageType, data, currentIndex, "foreach.element.pointer"
    );

    llvm::Value* element = builder.CreateLoad(
        storageType, elementPointer, "foreach.element"
    );

    builder.CreateStore(element, variableStorage);

    pushScope();
    scopes.back()[node.name] = {variableStorage, elementType};

    loopTargets.emplace_back(incrementBlock, afterBlock);

    std::vector<Node> body(
        node.children.begin() + 1, node.children.end()
    );

    bool bodyResult = generateStatements(body);

    loopTargets.pop_back();
    popScope();

    if (!bodyResult)
        return false;

    if (!isTerminated())
        builder.CreateBr(incrementBlock);

    builder.SetInsertPoint(incrementBlock);

    llvm::Value* oldIndex = builder.CreateLoad(
        int64Type, indexStorage, "foreach.index.old"
    );

    llvm::Value* nextIndex = builder.CreateAdd(
        oldIndex,
        llvm::ConstantInt::get(int64Type, 1),
        "foreach.index.next"
    );

    builder.CreateStore(nextIndex, indexStorage);
    builder.CreateBr(conditionBlock);

    builder.SetInsertPoint(afterBlock);
    return true;
}

llvm::Value* CodeGenerator::generateExpression(
    const Node& node,
    const std::string& expectedType
) {
    switch (node.type) {
        case NodeType::Literal: {
            if (node.literalType == "int") {
                try {
                    long long value = std::stoll(node.value);
                    return llvm::ConstantInt::getSigned(
                        llvm::Type::getInt64Ty(context),
                        value
                    );
                } catch (...) {
                    report("Invalid integer literal: " + node.value);
                    return nullptr;
                }
            }

            if (node.literalType == "float") {
                try {
                    double value = std::stod(node.value);
                    return llvm::ConstantFP::get(
                        llvm::Type::getDoubleTy(context),
                        value
                    );
                } catch (...) {
                    report("Invalid float literal: " + node.value);
                    return nullptr;
                }
            }

            if (node.literalType == "bool") {
                return llvm::ConstantInt::get(
                    llvm::Type::getInt1Ty(context),
                    node.value == "true"
                );
            }

            if (node.literalType == "string")
                return builder.CreateGlobalString(node.value);

            report("Unknown literal type: " + node.literalType);
            return nullptr;
        }

        case NodeType::Identifier:
            return findVariable(node.name);

        case NodeType::ArrayLiteral:
            return generateArrayLiteral(node, expectedType);

        case NodeType::Index:
            return generateIndex(node);

        case NodeType::Unary: {
            if (node.children.empty()) {
                report("Invalid unary expression.");
                return nullptr;
            }

            llvm::Value* value =
                generateExpression(node.children[0]);

            if (!value)
                return nullptr;

            if (node.operation == "-") {
                if (value->getType()->isDoubleTy())
                    return builder.CreateFNeg(value, "neg");
                if (value->getType()->isIntegerTy(64))
                    return builder.CreateNeg(value, "neg");
            }

            if (node.operation == "!" &&
                value->getType()->isIntegerTy(1)) {
                return builder.CreateNot(value, "not");
            }

            report("Invalid unary operation: " + node.operation);
            return nullptr;
        }

        case NodeType::Binary:
            return generateBinary(node);

        case NodeType::Call:
            return generateCall(node);

        default:
            report("Unsupported expression in LLVM backend.");
            return nullptr;
    }
}

llvm::Value* CodeGenerator::generateBinary(const Node& node) {
    if (node.children.size() != 2) {
        report("Invalid binary expression.");
        return nullptr;
    }

    // Handle logical operators before generating the right operand.
    // This guarantees true short-circuit evaluation.
    if (node.operation == "&&" || node.operation == "||") {
        llvm::Value* left = generateExpression(node.children[0]);

        if (!left)
            return nullptr;

        if (!left->getType()->isIntegerTy(1)) {
            report("Logical operator requires boolean operands.");
            return nullptr;
        }

        llvm::Function* function =
            builder.GetInsertBlock()->getParent();

        llvm::BasicBlock* leftBlock = builder.GetInsertBlock();

        llvm::BasicBlock* rightBlock =
            llvm::BasicBlock::Create(
                context, "logic.right", function
            );

        llvm::BasicBlock* mergeBlock =
            llvm::BasicBlock::Create(
                context, "logic.merge", function
            );

        if (node.operation == "&&")
            builder.CreateCondBr(left, rightBlock, mergeBlock);
        else
            builder.CreateCondBr(left, mergeBlock, rightBlock);

        builder.SetInsertPoint(rightBlock);

        llvm::Value* right =
            generateExpression(node.children[1]);

        if (!right)
            return nullptr;

        if (!right->getType()->isIntegerTy(1)) {
            report("Logical operator requires boolean operands.");
            return nullptr;
        }

        llvm::BasicBlock* actualRightBlock =
            builder.GetInsertBlock();

        bool rightReachesMerge = !actualRightBlock->hasTerminator();

        if (rightReachesMerge)
            builder.CreateBr(mergeBlock);

        builder.SetInsertPoint(mergeBlock);

        auto* result = builder.CreatePHI(
            llvm::Type::getInt1Ty(context),
            rightReachesMerge ? 2 : 1,
            "logic.result"
        );

        llvm::Value* shortCircuitValue =
            llvm::ConstantInt::get(
                llvm::Type::getInt1Ty(context),
                node.operation == "||" ? 1 : 0
            );

        result->addIncoming(shortCircuitValue, leftBlock);

        if (rightReachesMerge)
            result->addIncoming(right, actualRightBlock);

        return result;
    }

    llvm::Value* left = generateExpression(node.children[0]);
    llvm::Value* right = generateExpression(node.children[1]);

    if (!left || !right)
        return nullptr;

    llvm::Type* leftType = left->getType();
    llvm::Type* rightType = right->getType();

    if (node.operation == "+" &&
        leftType->isPointerTy() && rightType->isPointerTy()) {

        auto* pointerType = llvm::PointerType::getUnqual(context);
        auto* sizeType = llvm::Type::getInt64Ty(context);
        auto* byteType = llvm::Type::getInt8Ty(context);

        // Declare the C runtime functions.
        auto strlenFunction = module->getOrInsertFunction(
            "strlen",
            llvm::FunctionType::get(
                sizeType, {pointerType}, false
            )
        );

        auto memcpyFunction = module->getOrInsertFunction(
            "memcpy",
            llvm::FunctionType::get(
                pointerType,
                {pointerType, pointerType, sizeType},
                false
            )
        );

        // Calculate the lengths of both strings.
        llvm::Value* leftLength =
            builder.CreateCall(strlenFunction, {left}, "left.length");

        llvm::Value* rightLength =
            builder.CreateCall(strlenFunction, {right}, "right.length");

        auto* addOverflow = llvm::Intrinsic::getOrInsertDeclaration(
            module.get(),
            llvm::Intrinsic::uadd_with_overflow,
            {sizeType}
        );

        // Check leftLength + rightLength for unsigned overflow.
        llvm::Value* combinedResult = builder.CreateCall(
            addOverflow,
            {leftLength, rightLength},
            "combined.checked"
        );

        llvm::Value* combinedLength = builder.CreateExtractValue(
            combinedResult, 0, "combined.length"
        );

        llvm::Value* combinedOverflow = builder.CreateExtractValue(
            combinedResult, 1, "combined.overflow"
        );

        auto* combinedFailure = llvm::BasicBlock::Create(
            context, "concat.length.overflow", currentFunction
        );

        auto* combinedSuccess = llvm::BasicBlock::Create(
            context, "concat.length.valid", currentFunction
        );

        builder.CreateCondBr(
            combinedOverflow, combinedFailure, combinedSuccess
        );

        builder.SetInsertPoint(combinedFailure);
        builder.CreateCall(abortFunction);
        builder.CreateUnreachable();

        builder.SetInsertPoint(combinedSuccess);

        // Check the additional byte required for the null terminator.
        llvm::Value* allocationResult = builder.CreateCall(
            addOverflow,
            {
                combinedLength,
                llvm::ConstantInt::get(sizeType, 1)
            },
            "allocation.checked"
        );

        llvm::Value* allocationSize = builder.CreateExtractValue(
            allocationResult, 0, "allocation.size"
        );

        llvm::Value* allocationOverflow = builder.CreateExtractValue(
            allocationResult, 1, "allocation.overflow"
        );

        auto* allocationFailure = llvm::BasicBlock::Create(
            context, "concat.allocation.overflow", currentFunction
        );

        auto* allocationSuccess = llvm::BasicBlock::Create(
            context, "concat.allocation.valid", currentFunction
        );

        builder.CreateCondBr(
            allocationOverflow, allocationFailure, allocationSuccess
        );

        builder.SetInsertPoint(allocationFailure);
        builder.CreateCall(abortFunction);
        builder.CreateUnreachable();

        builder.SetInsertPoint(allocationSuccess);

        llvm::Value* buffer = allocateMemory(
            allocationSize,
            "concat.buffer"
        );

        // Copy the first string.
        builder.CreateCall(
            memcpyFunction,
            {buffer, left, leftLength}
        );

        // Copy the second string, including its null terminator.
        llvm::Value* secondDestination =
            builder.CreateInBoundsGEP(
                byteType,
                buffer,
                leftLength,
                "second.destination"
            );

        llvm::Value* secondSize =
            builder.CreateAdd(
                rightLength,
                llvm::ConstantInt::get(sizeType, 1)
            );

        builder.CreateCall(
            memcpyFunction,
            {secondDestination, right, secondSize}
        );

        registerAllocation(buffer);
        return buffer;
    }

    if (node.operation == "==" || node.operation == "!=") {
        if (leftType->isPointerTy() && rightType->isPointerTy()) {
            auto* pointerType = llvm::PointerType::getUnqual(context);
            auto* strcmpType = llvm::FunctionType::get(
                llvm::Type::getInt32Ty(context),
                {pointerType, pointerType},
                false
            );

            auto strcmpFunction =
                module->getOrInsertFunction("strcmp", strcmpType);

            llvm::Value* result =
                builder.CreateCall(strcmpFunction, {left, right});

            llvm::Value* zero =
                llvm::ConstantInt::get(
                    llvm::Type::getInt32Ty(context), 0
                );

            return node.operation == "=="
                ? builder.CreateICmpEQ(result, zero)
                : builder.CreateICmpNE(result, zero);
        }

        if (leftType != rightType) {
            if (leftType->isIntegerTy(64) && rightType->isDoubleTy())
                left = builder.CreateSIToFP(left, rightType);
            else if (leftType->isDoubleTy() && rightType->isIntegerTy(64))
                right = builder.CreateSIToFP(right, leftType);
            else {
                report("Incompatible equality operands.");
                return nullptr;
            }
        }

        return node.operation == "=="
            ? builder.CreateICmpEQ(left, right)
            : builder.CreateICmpNE(left, right);
    }

    bool numeric =
        (leftType->isIntegerTy(64) || leftType->isDoubleTy()) &&
        (rightType->isIntegerTy(64) || rightType->isDoubleTy());

    if (numeric && (leftType->isDoubleTy() || rightType->isDoubleTy())) {
        if (leftType->isIntegerTy(64))
            left = builder.CreateSIToFP(
                left, llvm::Type::getDoubleTy(context)
            );

        if (rightType->isIntegerTy(64))
            right = builder.CreateSIToFP(
                right, llvm::Type::getDoubleTy(context)
            );

        if (node.operation == "+") return builder.CreateFAdd(left, right);
        if (node.operation == "-") return builder.CreateFSub(left, right);
        if (node.operation == "*") return builder.CreateFMul(left, right);
        if (node.operation == "/") return builder.CreateFDiv(left, right);
        if (node.operation == "<") return builder.CreateFCmpOLT(left, right);
        if (node.operation == "<=") return builder.CreateFCmpOLE(left, right);
        if (node.operation == ">") return builder.CreateFCmpOGT(left, right);
        if (node.operation == ">=") return builder.CreateFCmpOGE(left, right);
    }

    if (numeric && leftType->isIntegerTy(64) &&
        rightType->isIntegerTy(64)) {
        if (node.operation == "+") return builder.CreateAdd(left, right);
        if (node.operation == "-") return builder.CreateSub(left, right);
        if (node.operation == "*") return builder.CreateMul(left, right);
        if (node.operation == "/") return builder.CreateSDiv(left, right);
        if (node.operation == "%") return builder.CreateSRem(left, right);
        if (node.operation == "<") return builder.CreateICmpSLT(left, right);
        if (node.operation == "<=") return builder.CreateICmpSLE(left, right);
        if (node.operation == ">") return builder.CreateICmpSGT(left, right);
        if (node.operation == ">=") return builder.CreateICmpSGE(left, right);
    }

    report("Unsupported binary operation: " + node.operation);
    return nullptr;
}

llvm::Value* CodeGenerator::generateCall(const Node& node) {
    if (node.name == "love_count") {
        if (node.children.size() != 1) {
            report("love_count requires exactly one array argument.");
            return nullptr;
        }

        llvm::Value* arrayValue =
            generateExpression(node.children[0]);

        if (!arrayValue)
            return nullptr;

        if (arrayValue->getType() != getArrayType()) {
            report("love_count requires an array.");
            return nullptr;
        }

        return builder.CreateExtractValue(
            arrayValue,
            1,
            "array.count"
        );
    }

    if (node.name == "love_random") {
        if (node.children.size() != 2) {
            report("love_random requires exactly two arguments.");
            return nullptr;
        }

        llvm::Value* minimum = generateExpression(node.children[0]);
        llvm::Value* maximum = generateExpression(node.children[1]);

        if (!minimum || !maximum)
            return nullptr;

        auto* int64Type = llvm::Type::getInt64Ty(context);
        auto* int32Type = llvm::Type::getInt32Ty(context);

        llvm::Value* invalidRange = builder.CreateICmpSGT(
            minimum,
            maximum,
            "random.invalid.range"
        );

        llvm::Function* function = builder.GetInsertBlock()->getParent();

        auto* invalidBlock = llvm::BasicBlock::Create(
            context, "random.invalid", function
        );

        auto* validBlock = llvm::BasicBlock::Create(
            context, "random.valid", function
        );

        builder.CreateCondBr(invalidRange, invalidBlock, validBlock);

        builder.SetInsertPoint(invalidBlock);
        builder.CreateCall(abortFunction);
        builder.CreateUnreachable();

        builder.SetInsertPoint(validBlock);

        // Unsigned modular arithmetic represents every possible
        // inclusive range, including the complete 2^64-value domain.
        llvm::Value* width = builder.CreateAdd(
            builder.CreateSub(maximum, minimum, "random.difference"),
            llvm::ConstantInt::get(int64Type, 1),
            "random.width"
        );

        llvm::Value* fullRange = builder.CreateICmpEQ(
            width,
            llvm::ConstantInt::get(int64Type, 0),
            "random.full.range"
        );

        // A zero width means the complete 64-bit domain.
        // Use one as a safe divisor in that special case.
        llvm::Value* safeWidth = builder.CreateSelect(
            fullRange,
            llvm::ConstantInt::get(int64Type, 1),
            width,
            "random.safe.width"
        );

        // Rejection-sampling threshold:
        // threshold = (2^64 - width) % width.
        // Values below this threshold are discarded, avoiding modulo bias.
        llvm::Value* negativeWidth = builder.CreateSub(
            llvm::ConstantInt::get(int64Type, 0),
            safeWidth,
            "random.negative.width"
        );

        llvm::Value* threshold = builder.CreateURem(
            negativeWidth,
            safeWidth,
            "random.threshold"
        );

        // Allocate the random buffer in the function entry block,
        // so repeated calls inside loops do not grow the stack.
        llvm::AllocaInst* randomStorage = createEntryAlloca(
            int64Type,
            "random.storage"
        );

        auto* randomLoop = llvm::BasicBlock::Create(
            context, "random.loop", function
        );

        auto* randomReadOk = llvm::BasicBlock::Create(
            context, "random.read.ok", function
        );

        auto* randomAccept = llvm::BasicBlock::Create(
            context, "random.accept", function
        );

        builder.CreateBr(randomLoop);
        builder.SetInsertPoint(randomLoop);

        if (useArc4Random) {
            // macOS: fill the eight-byte buffer using arc4random_buf.
            builder.CreateCall(
                arc4randomBufFunction,
                {
                    randomStorage,
                    llvm::ConstantInt::get(int64Type, 8)
                }
            );
            builder.CreateBr(randomReadOk);
        } else {
            auto* randomReadFail = llvm::BasicBlock::Create(
                context, "random.read.fail", function
            );

            llvm::Value* readSucceeded = nullptr;

            if (useBCryptRandom) {
                // Windows: use the system-preferred BCrypt RNG.
                llvm::Value* bcryptArguments[] = {
                    llvm::ConstantPointerNull::get(
                        llvm::cast<llvm::PointerType>(
                            randomStorage->getType()
                        )
                    ),
                    randomStorage,
                    llvm::ConstantInt::get(int32Type, 8),
                    llvm::ConstantInt::get(int32Type, 2)
                };

                llvm::Value* status = builder.CreateCall(
                    bcryptGenRandomFunction,
                    bcryptArguments,
                    "random.bcrypt.status"
                );

                readSucceeded = builder.CreateICmpEQ(
                    status,
                    llvm::ConstantInt::get(int32Type, 0),
                    "random.read.succeeded"
                );
            } else {
                // Linux: request exactly eight bytes from the kernel.
                llvm::Value* bytesRead = builder.CreateCall(
                    getrandomFunction,
                    {
                        randomStorage,
                        llvm::ConstantInt::get(int64Type, 8),
                        llvm::ConstantInt::get(int32Type, 0)
                    },
                    "random.bytes.read"
                );

                readSucceeded = builder.CreateICmpEQ(
                    bytesRead,
                    llvm::ConstantInt::get(int64Type, 8),
                    "random.read.succeeded"
                );
            }

            builder.CreateCondBr(
                readSucceeded,
                randomReadOk,
                randomReadFail
            );

            builder.SetInsertPoint(randomReadFail);
            builder.CreateCall(abortFunction);
            builder.CreateUnreachable();
        }

        builder.SetInsertPoint(randomReadOk);

        llvm::Value* randomBits = builder.CreateLoad(
            int64Type,
            randomStorage,
            "random.bits"
        );

        // Unsigned comparison is required for rejection sampling.
        llvm::Value* acceptable = builder.CreateICmpUGE(
            randomBits,
            threshold,
            "random.acceptable"
        );

        builder.CreateCondBr(
            acceptable,
            randomAccept,
            randomLoop
        );

        builder.SetInsertPoint(randomAccept);

        llvm::Value* offset = builder.CreateURem(
            randomBits,
            safeWidth,
            "random.offset"
        );

        offset = builder.CreateSelect(
            fullRange,
            randomBits,
            offset,
            "random.final.offset"
        );

        return builder.CreateAdd(
            minimum,
            offset,
            "random.result"
        );
    }

    auto found = functions.find(node.name);

    if (found == functions.end()) {
        report("Unknown function: " + node.name);
        return nullptr;
    }

    llvm::Function* function = found->second;

    if (function->arg_size() != node.children.size()) {
        report("Incorrect argument count for function: " + node.name);
        return nullptr;
    }

    auto parameterTypes = functionParameterTypes.find(node.name);

    if (parameterTypes == functionParameterTypes.end() ||
        parameterTypes->second.size() != node.children.size()) {
        report("Missing parameter type information for function: " +
               node.name);
        return nullptr;
    }

    std::vector<llvm::Value*> arguments;

    for (std::size_t i = 0; i < node.children.size(); ++i) {
        llvm::Value* argument = generateExpression(
            node.children[i], parameterTypes->second[i]
        );

        if (!argument)
            return nullptr;

        arguments.push_back(argument);
    }

    return builder.CreateCall(function, arguments, "call");
}

std::string CodeGenerator::ir() const {
    std::string output;
    llvm::raw_string_ostream stream(output);
    module->print(stream, nullptr);
    stream.flush();
    return output;
}

bool CodeGenerator::writeIR(const std::string& path) const {
    std::ofstream output(path);
    if (!output)
        return false;

    output << ir();
    return output.good();
}

}
