#include "Transpiler.h"

#include <cctype>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using Node = ASTnode::Node;
using NodeType = ASTnode::Node_Properties;

std::string Indent(std::size_t depth)
{
    return std::string(depth * 4, ' ');
}

std::string EscapeString(const std::string& value, char quote)
{
    std::string escaped;
    for (char character : value)
    {
        switch (character)
        {
        case '\\':
            escaped += "\\\\";
            break;
        case '\n':
            escaped += "\\n";
            break;
        case '\r':
            escaped += "\\r";
            break;
        case '\t':
            escaped += "\\t";
            break;
        case '\0':
            escaped += "\\000";
            break;
        default:
            if (character == quote)
            {
                escaped += '\\';
            }
            escaped += character;
            break;
        }
    }
    return escaped;
}

bool IsIdentifier(const std::string& value)
{
    if (value.empty() ||
        !(std::isalpha(static_cast<unsigned char>(value[0])) || value[0] == '_'))
    {
        return false;
    }

    for (char character : value)
    {
        if (!(std::isalnum(static_cast<unsigned char>(character)) || character == '_'))
        {
            return false;
        }
    }
    return true;
}

bool IsIntegerLiteral(const std::string& value)
{
    if (value.empty())
    {
        return false;
    }

    char* end = nullptr;
    std::strtoll(value.c_str(), &end, 10);
    return end != value.c_str() && *end == '\0';
}

bool IsFloatingLiteral(const std::string& value)
{
    if (value.empty())
    {
        return false;
    }

    char* end = nullptr;
    std::strtod(value.c_str(), &end);
    return end != value.c_str() && *end == '\0' &&
           value.find_first_of(".eE") != std::string::npos;
}

class Generator
{
  public:
    explicit Generator(const Node& program) : program_(program)
    {
    }

    std::string Generate()
    {
        if (program_.Type != NodeType::PROGRAM)
        {
            throw std::invalid_argument("Transpiler expected a PROGRAM root node");
        }

        output_ << "#include \"CBaseRuntime.h\"\n"
                   "#include <string>\n\n";

        EmitTypeDeclarations();
        EmitFunctionPrototypes();
        EmitGlobalVariables();

        const std::vector<const Node*> topLevelStatements = FindTopLevelStatements();
        if (!topLevelStatements.empty())
        {
            output_ << "static void __cbase_top_level()\n{\n";
            EmitStatements(topLevelStatements, 1, false);
            output_ << "}\n\n";
        }

        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::FUNCTION_DECL)
            {
                EmitFunctionDefinition(child);
            }
        }

        if (!topLevelStatements.empty() && !HasMainFunction())
        {
            output_ << "int main()\n{\n"
                       "    __cbase_top_level();\n"
                       "    return 0;\n"
                       "}\n";
        }

        return output_.str();
    }

  private:
    const Node& program_;
    mutable std::ostringstream output_;

    static std::string CheckedIdentifier(const std::string& name, const char* role)
    {
        if (!IsIdentifier(name))
        {
            throw std::runtime_error(std::string("Invalid C++ ") + role + ": " + name);
        }
        return name;
    }

    static std::string CppType(const std::string& type)
    {
        if (type == "INT" || type == "int")
        {
            return "int";
        }
        if (type == "DOUBLE" || type == "double")
        {
            return "double";
        }
        if (type == "BOOL" || type == "bool")
        {
            return "bool";
        }
        if (type == "CHAR" || type == "char")
        {
            return "char";
        }
        if (type == "STRING" || type == "string")
        {
            return "std::string";
        }
        if (type == "VOID" || type == "void")
        {
            return "void";
        }
        if (type == "AUTO" || type == "auto")
        {
            return "auto";
        }
        if (IsIdentifier(type))
        {
            return type;
        }
        throw std::runtime_error("Unsupported CBase type: " + type);
    }

    static const Node* FindChild(const Node& node, NodeType type)
    {
        for (const Node& child : node.Children)
        {
            if (child.Type == type)
            {
                return &child;
            }
        }
        return nullptr;
    }

    static const Node& RequireChild(const Node& node, NodeType type, const char* role)
    {
        const Node* child = FindChild(node, type);
        if (child == nullptr)
        {
            throw std::runtime_error(std::string("Malformed AST: missing ") + role);
        }
        return *child;
    }

    static std::string FunctionReturnType(const Node& function, bool isMain)
    {
        if (isMain)
        {
            if (!RequireChild(function, NodeType::FUNCTION_ARGS, "function arguments")
                     .Children.empty())
            {
                throw std::runtime_error("C++ main cannot have CBase function arguments");
            }
            return "int";
        }

        const Node* returnType = FindChild(function, NodeType::TYPE);
        if (returnType == nullptr || returnType->Value.empty())
        {
            return "void";
        }
        if (returnType->Value == "AUTO" || returnType->Value == "auto")
        {
            throw std::runtime_error("auto function return types are not supported by this backend");
        }
        return CppType(returnType->Value);
    }

    static std::string FunctionSignature(const Node& function, bool prototype)
    {
        const Node& nameNode = RequireChild(function, NodeType::FUNCTION_NAME, "function name");
        const std::string name = CheckedIdentifier(nameNode.Value, "function name");
        const bool isMain = name == "main";
        const std::string returnType = FunctionReturnType(function, isMain);
        const Node& arguments = RequireChild(function, NodeType::FUNCTION_ARGS, "function arguments");

        std::ostringstream signature;
        signature << returnType << ' ' << name << '(';
        for (std::size_t index = 0; index < arguments.Children.size(); ++index)
        {
            const Node& argument = arguments.Children[index];
            if (argument.Type != NodeType::DATA_TYPES || argument.Children.empty())
            {
                throw std::runtime_error("Malformed AST: invalid function argument");
            }
            const std::string type = CppType(argument.Children.front().Value);
            if (type == "auto" || type == "void")
            {
                throw std::runtime_error("auto and void function arguments are not supported");
            }
            const std::string argumentName = CheckedIdentifier(argument.Value, "argument name");
            if (index != 0)
            {
                signature << ", ";
            }
            signature << type << ' ' << argumentName;
        }
        signature << ')';
        if (prototype)
        {
            signature << ';';
        }
        return signature.str();
    }

    void EmitTypeDeclarations()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::ENUM_DECL)
            {
                EmitEnum(child);
            }
            else if (child.Type == NodeType::STRUCT_DECL)
            {
                EmitStruct(child);
            }
        }
    }

    void EmitEnum(const Node& node) const
    {
        if (node.Children.empty() || node.Children.front().Type != NodeType::ENUM_NAME)
        {
            throw std::runtime_error("Malformed AST: enum declaration has no name");
        }
        output_ << "enum class "
                << CheckedIdentifier(node.Children.front().Value, "enum name") << " {";
        for (std::size_t index = 1; index < node.Children.size(); ++index)
        {
            if (node.Children[index].Type != NodeType::ENUM_VALUE)
            {
                throw std::runtime_error("Malformed AST: invalid enum member");
            }
            output_ << (index == 1 ? " " : ", ")
                    << CheckedIdentifier(node.Children[index].Value, "enum value");
        }
        if (node.Children.size() > 1)
        {
            output_ << ' ';
        }
        output_ << "};\n\n";
    }

    void EmitStruct(const Node& node) const
    {
        if (node.Children.size() != 2 || node.Children[0].Type != NodeType::STRUCT_NAME ||
            node.Children[1].Type != NodeType::STRUCT_BODY)
        {
            throw std::runtime_error("Malformed AST: invalid struct declaration");
        }
        output_ << "struct " << CheckedIdentifier(node.Children[0].Value, "struct name")
                << "\n{\n";
        for (const Node& member : node.Children[1].Children)
        {
            if (member.Type != NodeType::DATA_TYPES || member.Children.empty())
            {
                throw std::runtime_error(
                    "Struct member type is missing from the AST; the frontend currently discards it");
            }
            output_ << "    " << CppType(member.Children.front().Value) << ' '
                    << CheckedIdentifier(member.Value, "struct member") << ";\n";
        }
        output_ << "};\n\n";
    }

    void EmitFunctionPrototypes()
    {
        bool emitted = false;
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::FUNCTION_DECL)
            {
                output_ << FunctionSignature(child, true) << '\n';
                emitted = true;
            }
        }
        if (emitted)
        {
            output_ << '\n';
        }
    }

    void EmitGlobalVariables()
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::VARIABLE_DECL)
            {
                output_ << EmitVariableDeclaration(child) << '\n';
            }
        }
        output_ << '\n';
    }

    std::vector<const Node*> FindTopLevelStatements() const
    {
        std::vector<const Node*> statements;
        for (const Node& child : program_.Children)
        {
            switch (child.Type)
            {
            case NodeType::VARIABLE_DECL:
            case NodeType::FUNCTION_DECL:
            case NodeType::STRUCT_DECL:
            case NodeType::ENUM_DECL:
            case NodeType::IMPORT:
                break;
            default:
                statements.push_back(&child);
                break;
            }
        }
        return statements;
    }

    bool HasMainFunction() const
    {
        for (const Node& child : program_.Children)
        {
            if (child.Type == NodeType::FUNCTION_DECL)
            {
                const Node* name = FindChild(child, NodeType::FUNCTION_NAME);
                if (name != nullptr && name->Value == "main")
                {
                    return true;
                }
            }
        }
        return false;
    }

    void EmitFunctionDefinition(const Node& function)
    {
        const Node& body = RequireChild(function, NodeType::FUNCTION_BODY, "function body");
        const Node& nameNode = RequireChild(function, NodeType::FUNCTION_NAME, "function name");
        const bool isMain = nameNode.Value == "main";
        output_ << FunctionSignature(function, false) << "\n{\n";
        if (isMain && !FindTopLevelStatements().empty())
        {
            output_ << "    __cbase_top_level();\n";
        }
        EmitStatements(body.Children, 1, isMain);
        output_ << "}\n\n";
    }

    std::string EmitVariableDeclaration(const Node& node) const
    {
        if (node.Children.size() != 3 || node.Children[0].Type != NodeType::TYPE ||
            node.Children[1].Type != NodeType::IDENTIFIER)
        {
            throw std::runtime_error("Malformed AST: invalid variable declaration");
        }
        const std::string type = CppType(node.Children[0].Value);
        const std::string name = CheckedIdentifier(node.Children[1].Value, "variable name");
        if (type == "void")
        {
            throw std::runtime_error("Variables cannot have type void");
        }
        return type + ' ' + name + " = " + Expression(node.Children[2]) + ';';
    }

    void EmitStatements(const std::vector<const Node*>& statements,
                        std::size_t depth,
                        bool isMain) const
    {
        for (std::size_t index = 0; index < statements.size(); ++index)
        {
            const Node& statement = *statements[index];
            if (statement.Type == NodeType::IF_STATEMENT &&
                (statement.Value == "else" || statement.Value == "else if"))
            {
                if (index == 0 || statements[index - 1]->Type != NodeType::IF_STATEMENT ||
                    (statements[index - 1]->Value != "if" &&
                     statements[index - 1]->Value != "else if"))
                {
                    throw std::runtime_error("An else statement must immediately follow an if");
                }
            }
            EmitStatement(statement, depth, isMain);
        }
    }

    void EmitStatements(const std::vector<Node>& statements,
                        std::size_t depth,
                        bool isMain) const
    {
        std::vector<const Node*> statementPointers;
        statementPointers.reserve(statements.size());
        for (const Node& statement : statements)
        {
            statementPointers.push_back(&statement);
        }
        EmitStatements(statementPointers, depth, isMain);
    }

    void EmitStatement(const Node& node, std::size_t depth, bool isMain) const
    {
        const std::string indent = Indent(depth);
        switch (node.Type)
        {
        case NodeType::VARIABLE_DECL:
            output_ << indent << EmitVariableDeclaration(node) << '\n';
            return;
        case NodeType::FUNCTION_CALL:
            output_ << indent << Expression(node) << ";\n";
            return;
        case NodeType::OPERATOR:
            if (node.Value == "=" || node.Value == "+=" || node.Value == "-=" ||
                node.Value == "*=" || node.Value == "/=" || node.Value == "%=")
            {
                output_ << indent << Expression(node) << ";\n";
                return;
            }
            throw std::runtime_error("Unsupported operator statement: " + node.Value);
        case NodeType::RETURN_STATEMENT:
            output_ << indent << "return";
            if (node.Children.empty())
            {
                output_ << (isMain ? " 0" : "") << ";\n";
            }
            else
            {
                output_ << ' ' << Expression(node.Children.front()) << ";\n";
            }
            return;
        case NodeType::BREAK_STATEMENT:
            output_ << indent << "break;\n";
            return;
        case NodeType::CONTINUE_STATEMENT:
            output_ << indent << "continue;\n";
            return;
        case NodeType::IF_STATEMENT:
            EmitIf(node, depth, isMain);
            return;
        case NodeType::WHILE_STATEMENT:
            EmitWhile(node, depth, isMain);
            return;
        case NodeType::FOR_STATEMENT:
            EmitFor(node, depth, isMain);
            return;
        case NodeType::ENUM_DECL:
            output_ << indent;
            EmitEnum(node);
            return;
        case NodeType::STRUCT_DECL:
            output_ << indent;
            EmitStruct(node);
            return;
        case NodeType::FUNCTION_BODY:
            output_ << indent << "{\n";
            EmitStatements(node.Children, depth + 1, isMain);
            output_ << indent << "}\n";
            return;
        case NodeType::IMPORT:
            return;
        default:
            throw std::runtime_error("Unsupported AST statement node type " +
                                     std::to_string(static_cast<int>(node.Type)));
        }
    }

    void EmitIf(const Node& node, std::size_t depth, bool isMain) const
    {
        const std::string indent = Indent(depth);
        if (node.Value == "else")
        {
            if (node.Children.size() != 1)
            {
                throw std::runtime_error("Malformed AST: else requires one body");
            }
            output_ << indent << "else ";
            EmitBlock(node.Children.front(), depth, isMain);
            return;
        }
        if (node.Value != "if" && node.Value != "else if")
        {
            throw std::runtime_error("Unsupported if statement kind: " + node.Value);
        }
        if (node.Children.size() != 2)
        {
            throw std::runtime_error("Malformed AST: if requires a condition and body");
        }
        output_ << indent << (node.Value == "else if" ? "else if (" : "if (")
                << Expression(node.Children[0]) << ") ";
        EmitBlock(node.Children[1], depth, isMain);
    }

    void EmitWhile(const Node& node, std::size_t depth, bool isMain) const
    {
        if (node.Children.size() != 2)
        {
            throw std::runtime_error("Malformed AST: while requires a condition and body");
        }
        output_ << Indent(depth) << "while (" << Expression(node.Children[0]) << ") ";
        EmitBlock(node.Children[1], depth, isMain);
    }

    void EmitFor(const Node& node, std::size_t depth, bool isMain) const
    {
        if (node.Children.size() != 4)
        {
            throw std::runtime_error("Malformed AST: for requires four children");
        }
        output_ << Indent(depth) << "for ("
                << VariableDeclarationWithoutSemicolon(node.Children[0]) << "; "
                << Expression(node.Children[1]) << "; "
                << Expression(node.Children[2]) << ") ";
        EmitBlock(node.Children[3], depth, isMain);
    }

    std::string VariableDeclarationWithoutSemicolon(const Node& node) const
    {
        std::string declaration = EmitVariableDeclaration(node);
        declaration.erase(declaration.size() - 1);
        return declaration;
    }

    void EmitBlock(const Node& node, std::size_t depth, bool isMain) const
    {
        if (node.Type != NodeType::FUNCTION_BODY)
        {
            throw std::runtime_error("Malformed AST: expected a block node");
        }
        output_ << "{\n";
        EmitStatements(node.Children, depth + 1, isMain);
        output_ << Indent(depth) << "}\n";
    }

    static std::string Expression(const Node& node)
    {
        switch (node.Type)
        {
        case NodeType::IDENTIFIER:
            return CheckedIdentifier(node.Value, "identifier");
        case NodeType::INT:
            if (!IsIntegerLiteral(node.Value))
            {
                throw std::runtime_error("Invalid integer literal: " + node.Value);
            }
            return node.Value;
        case NodeType::DOUBLE:
            if (!IsFloatingLiteral(node.Value))
            {
                throw std::runtime_error("Invalid floating-point literal: " + node.Value);
            }
            return node.Value;
        case NodeType::BOOL:
            if (node.Value != "true" && node.Value != "false")
            {
                throw std::runtime_error("Invalid boolean literal: " + node.Value);
            }
            return node.Value;
        case NodeType::STRING:
            return '"' + EscapeString(node.Value, '"') + '"';
        case NodeType::CHAR:
            if (node.Value.size() != 1)
            {
                throw std::runtime_error("Invalid character literal");
            }
            return '\'' + EscapeString(node.Value, '\'') + '\'';
        case NodeType::DATA_TYPES:
            if (node.Children.size() >= 3 &&
                (node.Children[1].Type == NodeType::OPERATOR ||
                 node.Children[1].Type == NodeType::ANDOR))
            {
                return '(' + Expression(node.Children[0]) + ' ' +
                       CheckedOperator(node.Children[1].Value) + ' ' +
                       Expression(node.Children[2]) + ')';
            }
            return UntypedValue(node.Value);
        case NodeType::OPERATOR:
            return OperatorExpression(node);
        case NodeType::FUNCTION_CALL:
        {
            const std::string functionName = CheckedIdentifier(node.Value, "function name");
            std::ostringstream call;
            call << (functionName == "print" ? "cbase::print" : functionName) << '(';
            for (std::size_t index = 0; index < node.Children.size(); ++index)
            {
                if (index != 0)
                {
                    call << ", ";
                }
                call << Expression(node.Children[index]);
            }
            call << ')';
            return call.str();
        }
        case NodeType::ANDOR:
            return OperatorExpression(node);
        default:
            throw std::runtime_error("Unsupported AST expression node type " +
                                     std::to_string(static_cast<int>(node.Type)));
        }
    }

    static std::string UntypedValue(const std::string& value)
    {
        if (value == "true" || value == "false" || IsIntegerLiteral(value) ||
            IsFloatingLiteral(value))
        {
            return value;
        }
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
        {
            return '"' + EscapeString(value.substr(1, value.size() - 2), '"') + '"';
        }
        return CheckedIdentifier(value, "expression identifier");
    }

    static std::string CheckedOperator(const std::string& op)
    {
        static const char* const supported[] = {
            "+", "-", "*", "/", "%", "=", "+=", "-=", "*=", "/=", "%=",
            "==", "!=", "<", ">", "<=", ">=", "&&", "||", "&", "|",
            "^", "<<", ">>", "!", "~", "++", "--"};
        for (const char* candidate : supported)
        {
            if (op == candidate)
            {
                return op;
            }
        }
        throw std::runtime_error("Unsupported operator: " + op);
    }

    static std::string OperatorExpression(const Node& node)
    {
        const std::string op = CheckedOperator(node.Value);
        if (node.Children.size() == 1 && (op == "++" || op == "--"))
        {
            return Expression(node.Children.front()) + op;
        }
        if (node.Children.size() == 2)
        {
            return '(' + Expression(node.Children[0]) + ' ' + op + ' ' +
                   Expression(node.Children[1]) + ')';
        }
        if (node.Children.size() == 1 && (op == "!" || op == "~" || op == "-" || op == "+"))
        {
            return op + Expression(node.Children.front());
        }
        throw std::runtime_error("Malformed AST: operator has an unsupported number of operands");
    }
};
}

std::string CBaseBackend::Transpiler::Transpile(const ASTnode::Node& program) const
{
    return Generator(program).Generate();
}
