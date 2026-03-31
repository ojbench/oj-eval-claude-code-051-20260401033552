#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <cctype>
#include <algorithm>

using namespace std;

enum TokenType {
    TOK_OPCODE, TOK_LABEL, TOK_NUMBER, TOK_ID, TOK_QUESTION,
    TOK_SEMICOLON, TOK_COLON, TOK_PLUS, TOK_MINUS,
    TOK_LPAREN, TOK_RPAREN, TOK_EOF
};

struct Token {
    TokenType type;
    string value;
    int line;
};

class Lexer {
private:
    string input;
    size_t pos;
    int line;

    void skipWhitespace() {
        while (pos < input.size() && (isspace(input[pos]) || input[pos] == '/')) {
            if (input[pos] == '/' && pos + 1 < input.size() && input[pos+1] == '/') {
                while (pos < input.size() && input[pos] != '\n') pos++;
            } else if (isspace(input[pos])) {
                if (input[pos] == '\n') line++;
                pos++;
            } else {
                break;
            }
        }
    }

public:
    Lexer(const string& inp) : input(inp), pos(0), line(1) {}

    Token nextToken() {
        skipWhitespace();
        if (pos >= input.size()) return {TOK_EOF, "", line};

        char ch = input[pos];

        if (ch == ';') { pos++; return {TOK_SEMICOLON, ";", line}; }
        if (ch == ':') { pos++; return {TOK_COLON, ":", line}; }
        if (ch == '+') { pos++; return {TOK_PLUS, "+", line}; }
        if (ch == '(') { pos++; return {TOK_LPAREN, "(", line}; }
        if (ch == ')') { pos++; return {TOK_RPAREN, ")", line}; }
        if (ch == '?') { pos++; return {TOK_QUESTION, "?", line}; }

        if (ch == '-') {
            pos++;
            if (pos < input.size() && isdigit(input[pos])) {
                string num = "-";
                while (pos < input.size() && isdigit(input[pos])) {
                    num += input[pos++];
                }
                return {TOK_NUMBER, num, line};
            }
            return {TOK_MINUS, "-", line};
        }

        if (isdigit(ch)) {
            string num;
            while (pos < input.size() && isdigit(input[pos])) {
                num += input[pos++];
            }
            return {TOK_NUMBER, num, line};
        }

        if (isalpha(ch) || ch == '_' || ch == '.') {
            string id;
            if (ch == '.') {
                id = ".";
                pos++;
            } else {
                while (pos < input.size() && (isalnum(input[pos]) || input[pos] == '_')) {
                    id += input[pos++];
                }
            }

            if (id == "msubleq" || id == "rsubleq" || id == "ldorst" || id == ".") {
                return {TOK_OPCODE, id, line};
            }
            return {TOK_ID, id, line};
        }

        pos++;
        return nextToken();
    }
};

struct Instruction {
    string opcode;
    vector<string> labels;
    vector<string> items;
    vector<string> itemLabels; // Label for each item (empty string if no label)
};

class Parser {
private:
    Lexer& lexer;
    Token currentToken;

    void advance() {
        currentToken = lexer.nextToken();
    }

    string parseTerm() {
        if (currentToken.type == TOK_MINUS) {
            advance();
            return "~" + parseTerm();
        }
        if (currentToken.type == TOK_LPAREN) {
            advance();
            string expr = parseExpr();
            if (currentToken.type == TOK_RPAREN) advance();
            return "(" + expr + ")";
        }
        if (currentToken.type == TOK_NUMBER) {
            string val = currentToken.value;
            advance();
            return val;
        }
        if (currentToken.type == TOK_QUESTION) {
            advance();
            return "?";
        }
        if (currentToken.type == TOK_ID) {
            string val = currentToken.value;
            advance();
            return val;
        }
        return "0";
    }

    string parseExpr() {
        string left = parseTerm();
        while (currentToken.type == TOK_PLUS || currentToken.type == TOK_MINUS) {
            string op = currentToken.value;
            advance();
            string right = parseTerm();
            left = left + op + right;
        }
        return left;
    }

public:
    Parser(Lexer& lex) : lexer(lex) {
        advance();
    }

    vector<Instruction> parse() {
        vector<Instruction> instructions;

        while (currentToken.type != TOK_EOF) {
            Instruction inst;

            while (currentToken.type == TOK_ID) {
                string label = currentToken.value;
                advance();
                if (currentToken.type == TOK_COLON) {
                    advance();
                    inst.labels.push_back(label);
                } else {
                    inst.items.push_back(parseExpr());
                    goto parse_items;
                }
            }

            if (currentToken.type == TOK_OPCODE) {
                inst.opcode = currentToken.value;
                advance();
            }

            parse_items:
            while (currentToken.type != TOK_SEMICOLON && currentToken.type != TOK_EOF) {
                if (currentToken.type == TOK_ID) {
                    string id = currentToken.value;
                    advance();
                    if (currentToken.type == TOK_COLON) {
                        advance();
                        // This is an inline label:value pair
                        string itemLabel = id;
                        string expr = parseExpr();
                        inst.items.push_back(expr);
                        inst.itemLabels.push_back(itemLabel);
                    } else {
                        string expr = id;
                        while (currentToken.type == TOK_PLUS || currentToken.type == TOK_MINUS) {
                            expr += currentToken.value;
                            advance();
                            expr += parseTerm();
                        }
                        inst.items.push_back(expr);
                        inst.itemLabels.push_back("");
                    }
                } else {
                    inst.items.push_back(parseExpr());
                    inst.itemLabels.push_back("");
                }
            }

            if (currentToken.type == TOK_SEMICOLON) {
                advance();
            }

            if (!inst.opcode.empty() || !inst.labels.empty() || !inst.items.empty()) {
                instructions.push_back(inst);
            }
        }

        return instructions;
    }
};

class Compiler {
private:
    vector<Instruction> instructions;
    map<string, int> labelAddresses;
    vector<int> memory;
    vector<int> instructionBoundaries; // Start address of each instruction's output
    int currentAddress;

    int evaluateExpression(const string& expr, int questionAddr) {
        if (expr == "?") return questionAddr;

        bool isNum = true;
        for (size_t i = 0; i < expr.size(); i++) {
            if (i == 0 && expr[i] == '-') continue;
            if (!isdigit(expr[i])) {
                isNum = false;
                break;
            }
        }
        if (isNum) return stoi(expr);

        if (labelAddresses.count(expr)) {
            return labelAddresses[expr];
        }

        int result = 0;
        int sign = 1;
        size_t i = 0;

        while (i < expr.size()) {
            if (expr[i] == '(' || expr[i] == ')') {
                i++;
                continue;
            }

            if (expr[i] == '+') {
                sign = 1;
                i++;
                continue;
            }

            if (expr[i] == '-') {
                sign = -sign;
                i++;
                continue;
            }

            if (expr[i] == '~') {
                sign = -sign;
                i++;
                continue;
            }

            string token;
            if (expr[i] == '?') {
                token = "?";
                i++;
            } else if (isdigit(expr[i])) {
                while (i < expr.size() && isdigit(expr[i])) {
                    token += expr[i++];
                }
            } else if (isalpha(expr[i]) || expr[i] == '_') {
                while (i < expr.size() && (isalnum(expr[i]) || expr[i] == '_')) {
                    token += expr[i++];
                }
            } else {
                i++;
                continue;
            }

            int value = 0;
            if (token == "?") {
                value = questionAddr;
            } else if (labelAddresses.count(token)) {
                value = labelAddresses[token];
            } else if (!token.empty()) {
                value = stoi(token);
            }

            result += sign * value;
            sign = 1;
        }

        return result;
    }

    void firstPass() {
        currentAddress = 0;

        for (const auto& inst : instructions) {
            // Handle instruction-level labels (at the start of the instruction)
            for (const auto& label : inst.labels) {
                labelAddresses[label] = currentAddress;
            }

            if (inst.opcode == ".") {
                // Handle inline labels for each item
                for (size_t i = 0; i < inst.items.size(); i++) {
                    if (i < inst.itemLabels.size() && !inst.itemLabels[i].empty()) {
                        labelAddresses[inst.itemLabels[i]] = currentAddress;
                    }
                    currentAddress++;
                }
            } else if (inst.opcode == "msubleq" || inst.opcode == "rsubleq") {
                // Always 4 units: opcode + 3 parameters
                // Handle inline labels for items
                int itemAddress = currentAddress + 1; // Skip opcode
                for (size_t i = 0; i < inst.items.size(); i++) {
                    if (i < inst.itemLabels.size() && !inst.itemLabels[i].empty()) {
                        labelAddresses[inst.itemLabels[i]] = itemAddress;
                    }
                    itemAddress++;
                }
                currentAddress += 4;
            } else if (inst.opcode == "ldorst") {
                // Handle inline labels for items
                int itemAddress = currentAddress + 1; // Skip opcode
                for (size_t i = 0; i < inst.items.size(); i++) {
                    if (i < inst.itemLabels.size() && !inst.itemLabels[i].empty()) {
                        labelAddresses[inst.itemLabels[i]] = itemAddress;
                    }
                    itemAddress++;
                }
                currentAddress += 1 + inst.items.size();
            } else if (!inst.opcode.empty()) {
                // Handle inline labels for items
                int itemAddress = currentAddress + 1; // Skip opcode
                for (size_t i = 0; i < inst.items.size(); i++) {
                    if (i < inst.itemLabels.size() && !inst.itemLabels[i].empty()) {
                        labelAddresses[inst.itemLabels[i]] = itemAddress;
                    }
                    itemAddress++;
                }
                currentAddress += 1 + inst.items.size();
            }
        }
    }

    void secondPass() {
        currentAddress = 0;

        for (auto& inst : instructions) {
            instructionBoundaries.push_back(currentAddress);

            if (inst.opcode == "msubleq") {
                memory.push_back(0);
                currentAddress++;

                vector<string> params = inst.items;
                vector<int> questionAddrs;

                // Compute the ? address for each original parameter
                for (size_t i = 0; i < params.size(); i++) {
                    questionAddrs.push_back(currentAddress + i + 1);
                }

                // Expand parameters
                if (params.size() == 1) {
                    params.push_back(params[0]);
                    questionAddrs.push_back(questionAddrs[0]); // Use same ? address
                }
                if (params.size() == 2) {
                    params.push_back("?");
                    questionAddrs.push_back(currentAddress + 2 + 1);
                }

                for (int i = 0; i < 3; i++) {
                    int val = evaluateExpression(params[i], questionAddrs[i]);
                    memory.push_back(val);
                    currentAddress++;
                }
            } else if (inst.opcode == "rsubleq") {
                memory.push_back(1);
                currentAddress++;

                vector<string> params = inst.items;
                vector<int> questionAddrs;

                // Compute the ? address for each original parameter
                for (size_t i = 0; i < params.size(); i++) {
                    questionAddrs.push_back(currentAddress + i + 1);
                }

                // Expand parameters
                if (params.size() == 1) {
                    params.push_back(params[0]);
                    questionAddrs.push_back(questionAddrs[0]); // Use same ? address
                }
                if (params.size() == 2) {
                    params.push_back("?");
                    questionAddrs.push_back(currentAddress + 2 + 1);
                }

                for (int i = 0; i < 3; i++) {
                    int val = evaluateExpression(params[i], questionAddrs[i]);
                    memory.push_back(val);
                    currentAddress++;
                }
            } else if (inst.opcode == "ldorst") {
                memory.push_back(2);
                currentAddress++;

                for (size_t i = 0; i < inst.items.size(); i++) {
                    int val = evaluateExpression(inst.items[i], currentAddress + 1);
                    memory.push_back(val);
                    currentAddress++;
                }
            } else if (inst.opcode == ".") {
                for (size_t i = 0; i < inst.items.size(); i++) {
                    int val = evaluateExpression(inst.items[i], currentAddress + 1);
                    memory.push_back(val);
                    currentAddress++;
                }
            }
        }
    }

public:
    Compiler(const vector<Instruction>& insts) : instructions(insts), currentAddress(0) {}

    void compile() {
        firstPass();
        secondPass();
    }

    void output() {
        instructionBoundaries.push_back(memory.size()); // Add end marker

        for (size_t instIdx = 0; instIdx < instructionBoundaries.size() - 1; instIdx++) {
            int start = instructionBoundaries[instIdx];
            int end = instructionBoundaries[instIdx + 1];

            for (int i = start; i < end; i++) {
                if (i > start) cout << " ";
                cout << memory[i];
            }
            cout << "\n";
        }
    }
};

int main() {
    string line, input;
    while (getline(cin, line)) {
        input += line + "\n";
    }

    Lexer lexer(input);
    Parser parser(lexer);
    vector<Instruction> instructions = parser.parse();

    Compiler compiler(instructions);
    compiler.compile();
    compiler.output();

    return 0;
}
