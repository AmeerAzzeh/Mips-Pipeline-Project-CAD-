// Instruction representation and the MIPS assembly parser.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace mips {

enum class Op {
    ADD, ADDI, SUB, MUL,
    AND, ANDI, OR, ORI, XOR, XORI, NOR,
    SLL, SRL, SRA,
    SLT, SLTI,
    LW, SW,
    BEQ, BNE, J,
    NOP
};

// Operand layout of an instruction (decides how it is parsed and printed).
enum class Format { R, I, Shift, Mem, Branch, Jump, None };

struct Instruction {
    Op op = Op::NOP;
    int rd = 0;              // R-type / shift destination
    int rs = 0;              // first source / base register
    int rt = 0;              // second source, or destination of I-type/LW
    int32_t imm = 0;         // immediate / memory offset
    int shamt = 0;           // shift amount
    int target = -1;         // static instruction index of branch/jump target
    std::string targetLabel; // label text of the target
    std::string immText;     // immediate exactly as written (dec or hex)
    std::vector<std::string> labels; // labels attached to this instruction
    int line = 0;            // 1-based source line
    int index = 0;           // static index in program

    Format format() const;
    std::string mnemonic() const;
    std::string toString() const;  // canonical assembly text

    int destReg() const;              // -1 when the instruction writes no register
    std::vector<int> srcRegs() const; // registers read (may contain 0)
    std::vector<std::pair<std::string, int>> namedSources() const; // ("rs",r)/("rt",r)

    bool isLoad() const { return op == Op::LW; }
    bool isStore() const { return op == Op::SW; }
    bool isMemory() const { return op == Op::LW || op == Op::SW; }
    bool isBranch() const { return op == Op::BEQ || op == Op::BNE; }
    bool isJump() const { return op == Op::J; }
    bool isControl() const { return isBranch() || isJump(); }
    bool writesRegister() const { return destReg() > 0; }
    std::string category() const;  // arithmetic / logical / shift / compare / memory / control / nop
};

struct Diagnostic {
    int line;
    std::string message;
};

struct Program {
    std::vector<Instruction> instrs;
    std::map<std::string, int> labels;   // label -> static index (may equal size())
    std::vector<Diagnostic> errors;
    std::vector<Diagnostic> warnings;
    bool ok() const { return errors.empty(); }
    size_t size() const { return instrs.size(); }
    std::string toSource() const;        // regenerate assembly including labels
};

class Parser {
public:
    static Program parse(const std::string& source);
    static int parseRegister(const std::string& token);  // -1 when invalid
    static bool parseImmediate(const std::string& token, long long& out);
    static constexpr int kMaxInstructions = 1000;
};

std::string regName(int r);
const std::vector<std::string>& registerNames();

}  // namespace mips
