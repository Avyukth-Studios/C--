#include "../../../Include/includes.h"

void JumpBasedStatements::ParseBreakStatement(int &i) {
    BreakStatementNode = ASTnode::MakeNode(ASTnode::BREAK_STATEMENT, "");
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != "break") {
        std::cerr << "Syntax Error: expected 'break'\n";
        return;
    }
    ++i;

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != ";") {
        std::cerr << "Syntax Error: missing ';' after 'break'\n";
        return;
    }
    ++i;
    BreakStatementNode.Value = "break";
}

void JumpBasedStatements::ParseReturnStatement(int &i) {
    ReturnStatementNode = ASTnode::MakeNode(ASTnode::RETURN_STATEMENT, "");
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != "return") {
        std::cerr << "Syntax Error: expected 'return'\n";
        return;
    }

    ++i;
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: expected expression or ';' after 'return'\n";
        return;
    }

    const bool isValid = Lexer::tokens[static_cast<size_t> (i)].TokenType == Lexer::STRING ||
                         Lexer::tokens[static_cast<size_t> (i)].TokenType == Lexer::BOOL ||
                         Lexer::tokens[static_cast<size_t> (i)].TokenType == Lexer::CHAR ||
                         Lexer::tokens[static_cast<size_t> (i)].TokenType == Lexer::INT ||
                         Lexer::tokens[static_cast<size_t> (i)].TokenType == Lexer::DOUBLE ||
                         Lexer::tokens[static_cast<size_t> (i)].TokenType == Lexer::IDENTIFIER;
    if (Lexer::tokens[static_cast<size_t> (i)].Value == ";") {
        ++i;
        ReturnStatementNode.Value = "return";
        return;
    }
    if (!isValid) {
        std::cerr << "Syntax Error: expected return expression\n";
        return;
    }
    const std::string returnValue = Lexer::tokens[static_cast<size_t> (i)].Value;
    ++i;

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != ";") {
        std::cerr << "Syntax Error: missing ';' after return expression\n";
        return;
    }
    ++i;
    ReturnStatementNode.Value = "return";
    ReturnStatementNode.Children.push_back(ASTnode::MakeNode(ASTnode::DATA_TYPES, returnValue));
}

void JumpBasedStatements::ParseContinueStatement(int &i) {
    ContinueStatementNode = ASTnode::MakeNode(ASTnode::CONTINUE_STATEMENT, "");
    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != "continue") {
        std::cerr << "Syntax Error: expected 'continue'\n";
        return;
    }
    ++i;

    if (i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size() ||
        Lexer::tokens[static_cast<size_t> (i)].Value != ";") {
        std::cerr << "Syntax Error: missing ';' after 'continue'\n";
        return;
    }
    ++i;
    ContinueStatementNode.Value = "continue";
}
