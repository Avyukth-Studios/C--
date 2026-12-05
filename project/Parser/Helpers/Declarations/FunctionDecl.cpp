#include "../../../Include/includes.h"

static Helper help;
void FunctionDeclaration::ParseFunctionDeclaration(int& i) {
    FunctionDeclarationNode = ASTnode::MakeNode(ASTnode::FUNCTION_DECL, "");
    FunctionName = ASTnode::MakeNode(ASTnode::FUNCTION_NAME, "");
    FunctionAlias = ASTnode::MakeNode(ASTnode::FUNCTION_ALIAS, "");
    ReturnType = ASTnode::MakeNode(ASTnode::TYPE, "");
    Arguments = ASTnode::MakeNode(ASTnode::FUNCTION_ARGS, "");
    FunctionBody = ASTnode::MakeNode(ASTnode::FUNCTION_BODY, "");

    if (!help.FindKeywords(i, "fn") ||
        !help.Universal(i, {true, true}) ||
        Lexer::tokens[static_cast<size_t> (i)].TokenType != Lexer::IDENTIFIER) {
        std::cerr << "Syntax Error: expected function name after 'fn'\n";
        return;
    }
    FunctionName = ASTnode::MakeNode(
        ASTnode::FUNCTION_NAME, Lexer::tokens[static_cast<size_t> (i)].Value);
    FunctionAlias = ASTnode::MakeNode(ASTnode::FUNCTION_ALIAS, FunctionName.Value);
    ++i;
    if (help.Universal(i, {true, true}) &&
        Lexer::tokens[static_cast<size_t>(i)].Value == "as") {
        ++i;
        if (!help.Universal(i, {true, true}) ||
            Lexer::tokens[static_cast<size_t>(i)].TokenType != Lexer::IDENTIFIER) {
            std::cerr << "Syntax Error: expected function alias after 'as'\n";
            return;
        }
        FunctionAlias.Value = Lexer::tokens[static_cast<size_t>(i)].Value;
        ++i;
    }
    if (!ParseArguments(i)) {
        std::cerr << "Syntax Error: invalid or missing function arguments\n";
        return;
    }

    if (help.FindKeywords(i, "->")) {
        if (!help.Universal(i, {true, true})) {
            std::cerr << "Syntax Error: unexpected end of input after '->'\n";
            return;
        }

        const std::string& typeValue = Lexer::tokens[static_cast<size_t>(i)].Value;
        std::string typeName;
        if (typeValue == "int") {
            typeName = "INT";
        } else if (typeValue == "double") {
            typeName = "DOUBLE";
        } else if (typeValue == "bool") {
            typeName = "BOOL";
        } else if (typeValue == "char") {
            typeName = "CHAR";
        } else if (typeValue == "string") {
            typeName = "STRING";
        } else if (typeValue == "void") {
            typeName = "VOID";
        } else if (typeValue == "auto") {
            typeName = "AUTO";
        } else {
            std::cerr << "Syntax Error: invalid function return type\n";
            return;
        }
        ReturnType = ASTnode::MakeNode(ASTnode::TYPE, typeName);
        ++i;
    }

    if (!ParseFunctionBody(i)) {
        std::cerr << "Syntax Error: invalid or unterminated function body\n";
        return;
    }

    FunctionDeclarationNode.Children.push_back(FunctionName);
    if (FunctionAlias.Value != FunctionName.Value) {
        FunctionDeclarationNode.Children.push_back(FunctionAlias);
    }
    if (!ReturnType.Value.empty()) {
        FunctionDeclarationNode.Children.push_back(ReturnType);
    }
    FunctionDeclarationNode.Children.push_back(Arguments);
    FunctionDeclarationNode.Children.push_back(FunctionBody);
}

bool FunctionDeclaration::ParseFunctionBody(int& i) {
    if (!help.Universal(i, {true, true, true, "["})) {
        std::cerr << "Syntax Error: missing '{' after function declaration\n";
        return false;
    }

    ++i;

    ControlFlowStatement controlFlow;
    JumpBasedStatements jumpStatements;
    Enum enumDeclaration;
    Struct structDeclaration;
    int loopIndex = 0;

    while (help.Universal(i, {true, true}) &&
           !help.Universal(i, {true, true, true, "]"})) {
        const int previousIndex = i;
        const std::string& currentValue = Lexer::tokens[static_cast<size_t> (i)].Value;

        if (currentValue == "var") {
            VariableDeclaration variableDeclaration;
            variableDeclaration.ParseVarDecl(i);
            if (variableDeclaration.VariableDeclarationNode.Children.size() >= 3) {
                FunctionBody.Children.push_back(variableDeclaration.VariableDeclarationNode);
            }
        } else if (currentValue == "fn") {
            FunctionDeclaration nestedFunction;
            nestedFunction.ParseFunctionDeclaration(i);
            if (nestedFunction.FunctionDeclarationNode.Children.size() >= 3) {
                FunctionBody.Children.push_back(nestedFunction.FunctionDeclarationNode);
            }
        } else if (currentValue == "enum") {
            enumDeclaration.ParseEnumDeclaration(i);
            if (!enumDeclaration.EnumNode.Children.empty()) {
                FunctionBody.Children.push_back(enumDeclaration.EnumNode);
            }
        } else if (currentValue == "struct") {
            structDeclaration.ParseStructDeclaration(i);
            if (!structDeclaration.StructNode.Children.empty()) {
                FunctionBody.Children.push_back(structDeclaration.StructNode);
            }
        } else if (currentValue == "if") {
            controlFlow.ParseIfStatement(i);
            if (!controlFlow.ControlFlowStatementNode.Value.empty()) {
                FunctionBody.Children.push_back(controlFlow.ControlFlowStatementNode);
            }
        } else if (currentValue == "else") {
            if (static_cast<size_t>(i) + 1 < Lexer::tokens.size() &&
                Lexer::tokens[static_cast<size_t>(i) + 1].Value == "if") {
                ++i;
                controlFlow.ParseIfStatement(i);
                if (!controlFlow.ControlFlowStatementNode.Value.empty()) {
                    controlFlow.ControlFlowStatementNode.Value = "else if";
                }
            } else {
                controlFlow.ParseElseStatement(i);
            }
            if (!controlFlow.ControlFlowStatementNode.Value.empty()) {
                FunctionBody.Children.push_back(controlFlow.ControlFlowStatementNode);
            }
        } else if (currentValue == "while") {
            IterationStatement iteration;
            iteration.ParseWhileStatement(i, loopIndex);
            if (!iteration.WhileStatementNode.Value.empty()) {
                FunctionBody.Children.push_back(iteration.WhileStatementNode);
            }
        } else if (currentValue == "for") {
            IterationStatement iteration;
            iteration.ParseForCondition(i, "");
            if (!iteration.ForStatementNode.Value.empty()) {
                FunctionBody.Children.push_back(iteration.ForStatementNode);
            }
        } else if (currentValue == "return") {
            jumpStatements.ParseReturnStatement(i);
            if (jumpStatements.ReturnStatementNode.Value == "return") {
                FunctionBody.Children.push_back(jumpStatements.ReturnStatementNode);
            }
        } else if (currentValue == "break") {
            jumpStatements.ParseBreakStatement(i);
            if (jumpStatements.BreakStatementNode.Value == "break") {
                FunctionBody.Children.push_back(jumpStatements.BreakStatementNode);
            }
        } else if (currentValue == "continue") {
            jumpStatements.ParseContinueStatement(i);
            if (jumpStatements.ContinueStatementNode.Value == "continue") {
                FunctionBody.Children.push_back(jumpStatements.ContinueStatementNode);
            }
        } else if (Lexer::tokens[static_cast<size_t>(i)].TokenType == Lexer::IDENTIFIER &&
                   static_cast<size_t>(i) + 1 < Lexer::tokens.size() &&
                   (Lexer::tokens[static_cast<size_t>(i) + 1].Value == "(" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "=" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "+=" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "-=" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "*=" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "/=" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "%=" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "++" ||
                    Lexer::tokens[static_cast<size_t>(i) + 1].Value == "--")) {
            ASTnode::Node statement = help.parseExpression(i);
            if ((statement.Type != ASTnode::DATA_TYPES ||
                 !statement.Value.empty() || !statement.Children.empty()) &&
                static_cast<size_t>(i) < Lexer::tokens.size() &&
                Lexer::tokens[static_cast<size_t>(i)].Value == ";") {
                ++i;
                FunctionBody.Children.push_back(statement);
            } else {
                std::cerr << "Syntax Error: invalid expression statement\n";
            }
        } else if (currentValue == "[") {
            FunctionBody.Children.push_back(help.parseBlock(i));
        } else {
            std::cerr << "Syntax Error: unexpected token in function body: "
                      << currentValue << '\n';
            ++i;
        }

        if (i <= previousIndex) {
            std::cerr << "Syntax Error: function body did not advance\n";
            return false;
        }
    }

    if (help.Universal(i, {true, true, true, "]"})) {
        ++i;
        return true;
    }
    std::cerr << "Syntax Error: missing '}' after function body\n";
    return false;
}
bool FunctionDeclaration::ParseArguments(int& i)
{
    if (!help.Universal(i, {true, true})) {
        std::cerr << "Syntax Error: unexpected end of input in function arguments\n";
        return false;
    }
    if (help.Universal(i, {false, false, true, "["})) {
        return true;
    }
    if (help.Universal(i, {false, false, true, "->"})) {
        return true;
    }
    if (!help.Universal(i, {false, false, true, "("})) {
        std::cerr << "Syntax Error: invalid function arguments\n";
        return false;
    }
    ++i;

    if (help.Universal(i, {false, false, true, ")"})) {
        ++i;
        return true;
    }

    while (true) {
        if (!help.Universal(i, {false, false, true, "var"})) {
            std::cerr << "Syntax Error: expected 'var' for function argument\n";
            return false;
        }

        ParseVariableDeclFunc(i);
        if (VariableDeclFunc.Value.empty()) {
            std::cerr << "Syntax Error: invalid function argument declaration\n";
            return false;
        }
        Arguments.Children.push_back(VariableDeclFunc);

        if (help.FindKeywords(i, ",")) {
            continue;
        }
        if (help.FindKeywords(i, ")")) {
            return true;
        }
            std::cerr << "Syntax Error: expected ',' or ')' in function arguments\n";
        return false;
    }
}

void FunctionDeclaration::ParseVariableDeclFunc(int& i)
{
    VariableDeclFunc = ASTnode::MakeNode(ASTnode::DATA_TYPES, "");

    if (!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input in function argument\n";
        return;
    }
    if (!help.Universal(i, {false, false, true, "var"})) {
        std::cerr << "Syntax Error: expected 'var' in function argument\n";
        return;
    }
    ++i;

    if (!help.Universal(i, {true, true})) {
        std::cerr << "Syntax Error: unexpected end of input after 'var' in function argument\n";
        return;
    }

    const bool isType =
        help.Universal(i, {false, false, true, "auto"}) ||
        help.Universal(i, {false, false, true, "int"}) ||
        help.Universal(i, {false, false, true, "double"}) ||
        help.Universal(i, {false, false, true, "bool"}) ||
        help.Universal(i, {false, false, true, "string"}) ||
        help.Universal(i, {false, false, true, "char"});
    if (!isType) {
        std::cerr << "Syntax Error: expected argument type\n";
        return;
    }

    const std::string typeValue = Lexer::tokens[static_cast<size_t> (i)].Value;
    VariableDeclFunc.Type = ASTnode::DATA_TYPES;
    VariableDeclFunc.Children.push_back(ASTnode::MakeNode(ASTnode::DATA_TYPES, typeValue));
    ++i;

    if (!help.Universal(i, {true, true, false, ""})) {
        std::cerr << "Syntax Error: unexpected end of input after argument type\n";
        return;
    }
    if (Lexer::tokens[static_cast<size_t> (i)].TokenType != Lexer::IDENTIFIER) {
        std::cerr << "Syntax Error: expected function argument name\n";
        return;
    }

    VariableDeclFunc.Value = Lexer::tokens[static_cast<size_t> (i)].Value;
    ++i;
}
