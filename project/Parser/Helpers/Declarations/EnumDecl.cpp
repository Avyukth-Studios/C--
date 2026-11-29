#include "../../../Include/includes.h"

void Enum::ParseEnumDeclaration(int& i) {
    EnumNode = ASTnode::MakeNode(ASTnode::ENUM_DECL, "");
    ASTnode::Node EnumName = ASTnode::MakeNode(ASTnode::ENUM_NAME, "");

    if(i < 0 || static_cast<size_t> (i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input in enum declaration\n";
        return;
    }
    if(Lexer::tokens[static_cast<size_t>(i)].Value != "enum") {
        std::cerr << "Syntax Error: expected 'enum'\n";
        return;
    }
    ++i;

    if(i < 0 || static_cast<size_t> (i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input after 'enum'\n";
        return;
    }
    if(Lexer::tokens[static_cast<size_t> (i)].TokenType != Lexer::IDENTIFIER) {
        std::cerr << "Syntax Error: expected enum name\n";
        return;
    }
    EnumName.Value = Lexer::tokens[static_cast<size_t> (i)].Value;
    ++i;
    
    if(i < 0 || static_cast<size_t> (i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input after enum name\n";
        return;
    }
    if(Lexer::tokens[static_cast<size_t> (i)].Value != "[") {
        std::cerr << "Syntax Error: missing '[' after enum name\n";
        return;
    }
    ++i;

    if(i < 0 || static_cast<size_t> (i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input in enum body\n";
        return;
    }

    EnumNode.Children.push_back(EnumName);

    while(i >= 0 &&
          static_cast<size_t>(i) < Lexer::tokens.size() &&
          Lexer::tokens[static_cast<size_t>(i)].Value != "]") {
        if(Lexer::tokens[static_cast<size_t>(i)].TokenType != Lexer::IDENTIFIER) {
            std::cerr << "Syntax Error: expected enum identifier\n";
            return;
        }
        const int previousIndex = i;
        ParseEnumBody(i);
        if (i <= previousIndex) {
            std::cerr << "Syntax Error: enum body did not advance\n";
            return;
        }
    }
    if(i < 0 || static_cast<size_t>(i) >= Lexer::tokens.size()) {
        EnumNode.Children.clear();
        std::cerr << "Syntax Error: unterminated enum body; missing ']'\n";
        return;
    }
    ++i;
}

void Enum::ParseEnumBody(int& i) {
    ASTnode::Node EnumBodyNames = ASTnode::MakeNode(ASTnode::ENUM_VALUE, "");

    if(i < 0 || static_cast<size_t> (i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input in enum body\n";
        return;
    }
    if(Lexer::tokens[static_cast<size_t> (i)].TokenType != Lexer::IDENTIFIER) {
        std::cerr << "Syntax Error: expected enum value\n";
        return;
    }
    EnumBodyNames.Value = Lexer::tokens[static_cast<size_t> (i)].Value;
    ++i;
    EnumNode.Children.push_back(EnumBodyNames);

    if(i < 0 || static_cast<size_t> (i) >= Lexer::tokens.size()) {
        std::cerr << "Syntax Error: unexpected end of input after enum value\n";
        return;
    }
    if(Lexer::tokens[static_cast<size_t> (i)].Value == ",") {
        ++i;
    }
}