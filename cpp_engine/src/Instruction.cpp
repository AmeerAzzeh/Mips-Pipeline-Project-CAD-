#include "Instruction.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace mips {

namespace {

struct OpInfo {
    const char* name;
    Op op;
    Format fmt;
};

const OpInfo kOps[] = {
    {"add", Op::ADD, Format::R},     {"addi", Op::ADDI, Format::I},
    {"sub", Op::SUB, Format::R},     {"mul", Op::MUL, Format::R},
    {"and", Op::AND, Format::R},     {"andi", Op::ANDI, Format::I},
    {"or", Op::OR, Format::R},       {"ori", Op::ORI, Format::I},
    {"xor", Op::XOR, Format::R},     {"xori", Op::XORI, Format::I},
    {"nor", Op::NOR, Format::R},     {"sll", Op::SLL, Format::Shift},
    {"srl", Op::SRL, Format::Shift}, {"sra", Op::SRA, Format::Shift},
    {"slt", Op::SLT, Format::R},     {"slti", Op::SLTI, Format::I},
    {"lw", Op::LW, Format::Mem},     {"sw", Op::SW, Format::Mem},
    {"beq", Op::BEQ, Format::Branch},{"bne", Op::BNE, Format::Branch},
    {"j", Op::J, Format::Jump},      {"nop", Op::NOP, Format::None},
};

const OpInfo* findOp(const std::string& m) {
    for (const auto& o : kOps)
        if (m == o.name) return &o;
    return nullptr;
}
const OpInfo& infoOf(Op op) {
    for (const auto& o : kOps)
        if (o.op == op) return o;
    return kOps[sizeof(kOps) / sizeof(kOps[0]) - 1];
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isLabelName(const std::string& s) {
    if (s.empty()) return false;
    if (!(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_' || s[0] == '.')) return false;
    for (char c : s)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.')) return false;
    return true;
}

int editDistance(const std::string& a, const std::string& b) {
    std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) prev[j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = static_cast<int>(i);
        for (size_t j = 1; j <= b.size(); ++j)
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] != b[j - 1])});
        std::swap(prev, cur);
    }
    return prev[b.size()];
}

std::string suggestion(const std::string& m) {
    int best = 99;
    std::string bestName;
    for (const auto& o : kOps) {
        int d = editDistance(m, o.name);
        if (d < best) { best = d; bestName = o.name; }
    }
    return best <= 2 ? " Did you mean '" + bestName + "'?" : "";
}

}  // namespace

const std::vector<std::string>& registerNames() {
    static const std::vector<std::string> names = {
        "$zero", "$at", "$v0", "$v1", "$a0", "$a1", "$a2", "$a3",
        "$t0", "$t1", "$t2", "$t3", "$t4", "$t5", "$t6", "$t7",
        "$s0", "$s1", "$s2", "$s3", "$s4", "$s5", "$s6", "$s7",
        "$t8", "$t9", "$k0", "$k1", "$gp", "$sp", "$fp", "$ra"};
    return names;
}

std::string regName(int r) {
    if (r < 0 || r > 31) return "$?";
    return registerNames()[r];
}

// ---------------------------------------------------------------- Instruction
Format Instruction::format() const { return infoOf(op).fmt; }
std::string Instruction::mnemonic() const { return infoOf(op).name; }

std::string Instruction::category() const {
    switch (op) {
        case Op::ADD: case Op::ADDI: case Op::SUB: case Op::MUL: return "arithmetic";
        case Op::AND: case Op::ANDI: case Op::OR: case Op::ORI:
        case Op::XOR: case Op::XORI: case Op::NOR: return "logical";
        case Op::SLL: case Op::SRL: case Op::SRA: return "shift";
        case Op::SLT: case Op::SLTI: return "compare";
        case Op::LW: case Op::SW: return "memory";
        case Op::BEQ: case Op::BNE: case Op::J: return "control";
        default: return "nop";
    }
}

std::string Instruction::toString() const {
    std::ostringstream os;
    const std::string m = mnemonic();
    const std::string immStr = immText.empty() ? std::to_string(imm) : immText;
    switch (format()) {
        case Format::R:
            os << m << " " << regName(rd) << ", " << regName(rs) << ", " << regName(rt);
            break;
        case Format::I:
            os << m << " " << regName(rt) << ", " << regName(rs) << ", " << immStr;
            break;
        case Format::Shift:
            os << m << " " << regName(rd) << ", " << regName(rt) << ", " << shamt;
            break;
        case Format::Mem:
            os << m << " " << regName(rt) << ", " << immStr << "(" << regName(rs) << ")";
            break;
        case Format::Branch:
            os << m << " " << regName(rs) << ", " << regName(rt) << ", " << targetLabel;
            break;
        case Format::Jump: os << m << " " << targetLabel; break;
        case Format::None: os << m; break;
    }
    return os.str();
}

int Instruction::destReg() const {
    switch (format()) {
        case Format::R:
        case Format::Shift: return rd;
        case Format::I: return rt;
        case Format::Mem: return op == Op::LW ? rt : -1;
        default: return -1;
    }
}

std::vector<std::pair<std::string, int>> Instruction::namedSources() const {
    switch (format()) {
        case Format::R: return {{"rs", rs}, {"rt", rt}};
        case Format::I: return {{"rs", rs}};
        case Format::Shift: return {{"rt", rt}};
        case Format::Mem:
            if (op == Op::SW) return {{"rs", rs}, {"rt", rt}};
            return {{"rs", rs}};
        case Format::Branch: return {{"rs", rs}, {"rt", rt}};
        default: return {};
    }
}

std::vector<int> Instruction::srcRegs() const {
    std::vector<int> v;
    for (auto& p : namedSources()) v.push_back(p.second);
    return v;
}

std::string Program::toSource() const {
    std::ostringstream os;
    for (const auto& in : instrs) {
        for (const auto& l : in.labels) os << l << ":\n";
        os << "    " << in.toString() << "\n";
    }
    for (const auto& kv : labels)
        if (kv.second == static_cast<int>(instrs.size())) os << kv.first << ":\n";
    return os.str();
}

// --------------------------------------------------------------------- Parser
int Parser::parseRegister(const std::string& tokenIn) {
    std::string t = lower(trim(tokenIn));
    if (t.size() < 2 || t[0] != '$') return -1;
    std::string body = t.substr(1);
    if (std::all_of(body.begin(), body.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        if (body.size() > 2) return -1;
        int n = std::stoi(body);
        return (n >= 0 && n <= 31) ? n : -1;
    }
    if (body == "s8") return 30;
    const auto& names = registerNames();
    for (int i = 0; i < 32; ++i)
        if (names[i] == t) return i;
    return -1;
}

bool Parser::parseImmediate(const std::string& tokenIn, long long& out) {
    std::string t = lower(trim(tokenIn));
    if (t.empty()) return false;
    bool neg = false;
    size_t p = 0;
    if (t[0] == '+' || t[0] == '-') { neg = t[0] == '-'; p = 1; }
    if (p >= t.size()) return false;
    long long v = 0;
    if (t.size() - p > 2 && t[p] == '0' && t[p + 1] == 'x') {
        p += 2;
        if (p >= t.size() || t.size() - p > 8) return false;
        for (; p < t.size(); ++p) {
            char c = t[p];
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else return false;
            v = v * 16 + d;
        }
    } else {
        if (t.size() - p > 11) return false;
        for (; p < t.size(); ++p) {
            char c = t[p];
            if (c < '0' || c > '9') return false;
            v = v * 10 + (c - '0');
        }
    }
    out = neg ? -v : v;
    return true;
}

Program Parser::parse(const std::string& source) {
    Program prog;
    struct PendingTarget { int instr; std::string label; int line; };
    std::vector<PendingTarget> pending;
    std::vector<std::string> pendingLabels;

    std::istringstream in(source);
    std::string raw;
    int lineNo = 0;
    while (std::getline(in, raw)) {
        ++lineNo;
        std::string line = raw;
        size_t c = line.find_first_of("#;");
        if (c != std::string::npos) line = line.substr(0, c);
        line = trim(line);

        // Leading labels: "name:" (possibly several, possibly followed by an instruction)
        while (true) {
            size_t colon = line.find(':');
            if (colon == std::string::npos) break;
            std::string name = trim(line.substr(0, colon));
            if (!isLabelName(name)) {
                prog.errors.push_back({lineNo, "Invalid label name '" + name + "'. Labels must start with a letter or '_' and contain only letters, digits, '_' or '.'"});
                line.clear();
                break;
            }
            if (prog.labels.count(name) || std::find(pendingLabels.begin(), pendingLabels.end(), name) != pendingLabels.end()) {
                prog.errors.push_back({lineNo, "Label '" + name + "' is defined more than once."});
            } else {
                pendingLabels.push_back(name);
            }
            line = trim(line.substr(colon + 1));
        }
        if (line.empty()) continue;

        // Normalise "off ( $r )" -> "off($r)" and commas -> spaces.
        std::string norm;
        for (size_t k = 0; k < line.size(); ++k) {
            char ch = line[k];
            if (ch == ',') { norm += ' '; continue; }
            if (ch == '(' || ch == ')') {
                while (!norm.empty() && (norm.back() == ' ' || norm.back() == '\t')) norm.pop_back();
                norm += ch;
                while (k + 1 < line.size() && (line[k + 1] == ' ' || line[k + 1] == '\t')) ++k;
                continue;
            }
            norm += ch;
        }
        std::istringstream ts(norm);
        std::vector<std::string> tok;
        std::string w;
        while (ts >> w) tok.push_back(w);
        if (tok.empty()) continue;

        std::string m = lower(tok[0]);
        const OpInfo* info = findOp(m);
        if (!info) {
            prog.errors.push_back({lineNo, "Unknown instruction '" + tok[0] + "'." + suggestion(m)});
            continue;
        }
        if (static_cast<int>(prog.instrs.size()) >= kMaxInstructions) {
            prog.errors.push_back({lineNo, "Program too long (maximum " + std::to_string(kMaxInstructions) + " instructions)."});
            break;
        }
        Instruction ins;
        ins.op = info->op;
        ins.line = lineNo;
        ins.index = static_cast<int>(prog.instrs.size());
        std::vector<std::string> ops(tok.begin() + 1, tok.end());
        std::string err;

        auto expect = [&](size_t n, const char* syntax) {
            if (ops.size() != n) {
                err = "'" + m + "' expects " + std::to_string(n) + " operand(s), got " +
                      std::to_string(ops.size()) + ". Syntax: " + syntax;
                return false;
            }
            return true;
        };
        auto reg = [&](const std::string& t, int& out) {
            out = parseRegister(t);
            if (out < 0) {
                err = t.size() && t[0] != '$' ? "'" + t + "' is not a register (registers start with '$', e.g. $t0)."
                                              : "Unknown register '" + t + "'.";
                return false;
            }
            return true;
        };
        auto immv = [&](const std::string& t, long long lo, long long hi, long long& out) {
            if (!parseImmediate(t, out)) { err = "Invalid immediate value '" + t + "' (use decimal like -12 or hex like 0x1F)."; return false; }
            if (out < lo || out > hi) {
                err = "Immediate " + t + " out of range [" + std::to_string(lo) + ", " + std::to_string(hi) + "].";
                return false;
            }
            return true;
        };

        bool good = true;
        long long v = 0;
        switch (info->fmt) {
            case Format::R:
                good = expect(3, (m + " $rd, $rs, $rt").c_str()) && reg(ops[0], ins.rd) && reg(ops[1], ins.rs) && reg(ops[2], ins.rt);
                break;
            case Format::I: {
                bool zeroExt = (ins.op == Op::ANDI || ins.op == Op::ORI || ins.op == Op::XORI);
                good = expect(3, (m + " $rt, $rs, imm").c_str()) && reg(ops[0], ins.rt) && reg(ops[1], ins.rs) &&
                       immv(ops[2], zeroExt ? 0 : -32768, zeroExt ? 65535 : 32767, v);
                if (good) { ins.imm = static_cast<int32_t>(v); ins.immText = ops[2]; }
                break;
            }
            case Format::Shift:
                good = expect(3, (m + " $rd, $rt, shamt").c_str()) && reg(ops[0], ins.rd) && reg(ops[1], ins.rt) && immv(ops[2], 0, 31, v);
                if (good) ins.shamt = static_cast<int>(v);
                break;
            case Format::Mem: {
                good = expect(2, (m + " $rt, offset($rs)").c_str()) && reg(ops[0], ins.rt);
                if (!good) break;
                const std::string& mo = ops[1];
                size_t lp = mo.find('('), rp = mo.rfind(')');
                if (lp == std::string::npos || rp == std::string::npos || rp < lp || rp != mo.size() - 1) {
                    err = "Memory operand must look like offset($base), e.g. 4($t0).";
                    good = false;
                    break;
                }
                std::string off = mo.substr(0, lp);
                good = reg(mo.substr(lp + 1, rp - lp - 1), ins.rs);
                if (!good) break;
                if (off.empty()) { ins.imm = 0; ins.immText = "0"; }
                else {
                    good = immv(off, -32768, 32767, v);
                    if (good) { ins.imm = static_cast<int32_t>(v); ins.immText = off; }
                }
                break;
            }
            case Format::Branch:
                good = expect(3, (m + " $rs, $rt, label").c_str()) && reg(ops[0], ins.rs) && reg(ops[1], ins.rt);
                if (good) {
                    if (!isLabelName(ops[2])) { err = "Branch target must be a label, got '" + ops[2] + "'."; good = false; }
                    else { ins.targetLabel = ops[2]; pending.push_back({ins.index, ops[2], lineNo}); }
                }
                break;
            case Format::Jump:
                good = expect(1, "j label");
                if (good) {
                    if (!isLabelName(ops[0])) { err = "Jump target must be a label, got '" + ops[0] + "'."; good = false; }
                    else { ins.targetLabel = ops[0]; pending.push_back({ins.index, ops[0], lineNo}); }
                }
                break;
            case Format::None:
                good = expect(0, "nop");
                break;
        }
        if (!good) {
            prog.errors.push_back({lineNo, err});
            continue;
        }
        if (ins.destReg() == 0)
            prog.warnings.push_back({lineNo, "Writes to $zero are discarded ($zero is hard-wired to 0)."});
        for (auto& l : pendingLabels) prog.labels[l] = ins.index;
        ins.labels = pendingLabels;
        pendingLabels.clear();
        prog.instrs.push_back(ins);
    }
    // Labels after the last instruction point just past the end (program exit).
    for (auto& l : pendingLabels) prog.labels[l] = static_cast<int>(prog.instrs.size());

    for (auto& p : pending) {
        auto it = prog.labels.find(p.label);
        if (it == prog.labels.end()) {
            prog.errors.push_back({p.line, "Undefined label '" + p.label + "'."});
        } else if (p.instr < static_cast<int>(prog.instrs.size())) {
            prog.instrs[p.instr].target = it->second;
        }
    }
    std::sort(prog.errors.begin(), prog.errors.end(), [](const Diagnostic& a, const Diagnostic& b) { return a.line < b.line; });
    return prog;
}

}  // namespace mips
