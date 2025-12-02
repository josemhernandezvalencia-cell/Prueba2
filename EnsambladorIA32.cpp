#include "EnsambladorIA32.hpp"
#include <fstream>
#include <sstream>
#include <algorithm>

using namespace std;

EnsambladorIA32::EnsambladorIA32() {}

Reg32 parseRegister(const string& r) {
    string s = r;
    for (auto& c : s) c = toupper(c);
    if (s == "EAX") return Reg32::EAX;
    if (s == "EBX") return Reg32::EBX;
    if (s == "ECX") return Reg32::ECX;
    if (s == "EDX") return Reg32::EDX;
    if (s == "ESI") return Reg32::ESI;
    if (s == "EDI") return Reg32::EDI;
    if (s == "EBP") return Reg32::EBP;
    if (s == "ESP") return Reg32::ESP;
    return Reg32::NONE;
}

bool EnsambladorIA32::isRegister(const string& s) {
    return parseRegister(s) != Reg32::NONE;
}

vector<string> EnsambladorIA32::tokenize(const string& line) {
    vector<string> tok;
    string t;
    stringstream ss(line);
    while (ss >> t) tok.push_back(t);
    return tok;
}

void EnsambladorIA32::emit(uint8_t b) {
    code.push_back(b);
    locationCounter++;
}

void EnsambladorIA32::emit32(int32_t v) {
    uint8_t* p = (uint8_t*)&v;
    for (int i = 0; i < 4; i++) emit(p[i]);
}

void EnsambladorIA32::patchPending() {
    for (auto& p : pending) {
        int pos = p.position;
        int32_t rel = symbolTable[p.label] - (pos + p.instr_size);
        for (int i = 0; i < 4; i++) code[pos + i] = (rel >> (8 * i)) & 0xFF;
    }
}

Operand EnsambladorIA32::parseOperand(const string& tk) {
    Operand op;
    string s = tk;
    if (isRegister(s)) {
        op.type = OperandType::REG;
        op.reg = parseRegister(s);
        return op;
    }
    if (isdigit(s[0]) || (s[0] == '-' && isdigit(s[1]))) {
        op.type = OperandType::IMM;
        op.imm = stoi(s);
        return op;
    }
    if (s[0] == '[' && s.back() == ']') {
        string inner = s.substr(1, s.size() - 2);
        size_t plus = inner.find('+');
        size_t minus = inner.find('-');
        if (isRegister(inner)) {
            op.type = OperandType::MEM;
            op.base = parseRegister(inner);
            return op;
        }
        if (plus != string::npos) {
            string b = inner.substr(0, plus);
            string rest = inner.substr(plus + 1);
            size_t mul = rest.find('*');
            if (mul != string::npos) {
                op.type = OperandType::MEM;
                op.base = parseRegister(b);
                op.index = parseRegister(rest.substr(0, mul));
                op.scale = stoi(rest.substr(mul + 1));
                return op;
            }
        }
        op.type = OperandType::MEM;
        op.label = inner;
        return op;
    }
    op.type = OperandType::LABEL;
    op.label = s;
    return op;
}

void EnsambladorIA32::emitModRM_Reg_Reg(Reg32 dst, Reg32 src) {
    uint8_t mod = 0b11 << 6;
    uint8_t reg = (uint8_t)dst & 7;
    uint8_t rm = (uint8_t)src & 7;
    emit(mod | (reg << 3) | rm);
}

void EnsambladorIA32::emitModRM_Reg_Mem(Reg32 reg, const Operand& mem) {
    uint8_t mod = 0;
    uint8_t r = ((uint8_t)reg & 7) << 3;
    if (mem.base != Reg32::NONE && mem.index == Reg32::NONE && mem.disp == 0) {
        uint8_t rm = (uint8_t)mem.base & 7;
        if (mem.base == Reg32::ESP) {
            emit(0x04 | r | (mod << 6));
            emit(0x24);
        }
        else {
            emit(rm | r | (mod << 6));
        }
        return;
    }
    if (mem.base == Reg32::NONE && mem.label.size()) {
        emit(r | 0x05);
        emit32(0);
        return;
    }
    if (mem.index != Reg32::NONE) {
        uint8_t rm = 0b100;
        emit(r | rm);
        uint8_t ss = (mem.scale == 1 ? 0 : mem.scale == 2 ? 1 : mem.scale == 4 ? 2 : 3);
        uint8_t ib = (uint8_t)mem.index & 7;
        uint8_t bb = (uint8_t)mem.base & 7;
        emit((ss << 6) | (ib << 3) | bb);
        return;
    }
    emit(r | ((uint8_t)mem.base & 7));
}

void EnsambladorIA32::emitModRM_Mem_Reg(const Operand& mem, Reg32 reg) {
    uint8_t mod = 0;
    uint8_t r = ((uint8_t)reg & 7) << 3;
    if (mem.base != Reg32::NONE) {
        uint8_t rm = (uint8_t)mem.base & 7;
        if (rm == 4) {
            emit(r | 0x04);
            emit(0x24);
        }
        else {
            emit(r | rm);
        }
        return;
    }
    emit(r | 0x05);
    emit32(0);
}

void EnsambladorIA32::genMOV(const Operand& dst, const Operand& src) {
    if (dst.type == OperandType::REG && src.type == OperandType::IMM) {
        emit(0xB8 + ((uint8_t)dst.reg & 7));
        emit32(src.imm);
        return;
    }
    if (dst.type == OperandType::REG && src.type == OperandType::LABEL) {
        emit(0x8B);
        Operand mem = src;
        mem.base = Reg32::NONE;
        emitModRM_Reg_Mem(dst.reg, mem);
        return;
    }
    if (dst.type == OperandType::REG && src.type == OperandType::MEM) {
        emit(0x8B);
        emitModRM_Reg_Mem(dst.reg, src);
        return;
    }
    if (dst.type == OperandType::MEM && src.type == OperandType::REG) {
        emit(0x89);
        emitModRM_Mem_Reg(dst, src.reg);
        return;
    }
}

void EnsambladorIA32::genADD(const Operand& dst, const Operand& src) {
    if (dst.type == OperandType::REG && src.type == OperandType::REG) {
        emit(0x01);
        emitModRM_Reg_Reg(src.reg, dst.reg);
    }
    if (dst.type == OperandType::REG && src.type == OperandType::IMM) {
        emit(0x81);
        emit(((uint8_t)dst.reg & 7) << 3);
        emit32(src.imm);
    }
}

void EnsambladorIA32::genSUB(const Operand& dst, const Operand& src) {
    if (dst.type == OperandType::REG && src.type == OperandType::REG) {
        emit(0x29);
        emitModRM_Reg_Reg(src.reg, dst.reg);
    }
    if (dst.type == OperandType::REG && src.type == OperandType::IMM) {
        emit(0x81);
        emit(((uint8_t)dst.reg & 7) << 3 | 5 << 3);
        emit32(src.imm);
    }
}

void EnsambladorIA32::genCMP(const Operand& dst, const Operand& src) {
    if (dst.type == OperandType::REG && src.type == OperandType::IMM) {
        emit(0x81);
        emit(((uint8_t)dst.reg & 7) << 3 | 7 << 3);
        emit32(src.imm);
    }
}

void EnsambladorIA32::genXOR(const Operand& dst, const Operand& src) {
    if (dst.type == OperandType::REG && src.type == OperandType::REG) {
        emit(0x31);
        emitModRM_Reg_Reg(dst.reg, src.reg);
    }
}

void EnsambladorIA32::genAND(const Operand& dst, const Operand& src) {
    if (dst.type == OperandType::REG && src.type == OperandType::REG) {
        emit(0x21);
        emitModRM_Reg_Reg(src.reg, dst.reg);
    }
}

void EnsambladorIA32::genOR(const Operand& dst, const Operand& src) {
    if (dst.type == OperandType::REG && src.type == OperandType::REG) {
        emit(0x09);
        emitModRM_Reg_Reg(src.reg, dst.reg);
    }
}

void EnsambladorIA32::genIMUL(const Operand& dst, const Operand& src) {
    emit(0x0F);
    emit(0xAF);
    emitModRM_Reg_Reg(dst.reg, src.reg);
}

void EnsambladorIA32::genIDIV(const Operand& src) {
    emit(0xF7);
    emit(((uint8_t)src.reg & 7) | 0x38);
}

void EnsambladorIA32::genJMP(const string& label) {
    emit(0xE9);
    pending.push_back({ label, locationCounter, 4 });
    emit32(0);
}

void EnsambladorIA32::genJE(const string& label) {
    emit(0x0F);
    emit(0x84);
    pending.push_back({ label, locationCounter, 4 });
    emit32(0);
}

void EnsambladorIA32::genJNE(const string& label) {
    emit(0x0F);
    emit(0x85);
    pending.push_back({ label, locationCounter, 4 });
    emit32(0);
}

void EnsambladorIA32::genJLE(const string& label) {
    emit(0x0F);
    emit(0x8E);
    pending.push_back({ label, locationCounter, 4 });
    emit32(0);
}

void EnsambladorIA32::genCALL(const string& label) {
    emit(0xE8);
    pending.push_back({ label, locationCounter, 4 });
    emit32(0);
}

void EnsambladorIA32::genRET() {
    emit(0xC3);
}

void EnsambladorIA32::genINT(int imm) {
    emit(0xCD);
    emit((uint8_t)imm);
}

void EnsambladorIA32::processDirective(const vector<string>& tok) {
    if (tok[0] == "section") currentSection = tok[1];
    if (tok[0] == "global") return;
    if (tok.size() >= 3 && tok[1] == "dd") {
        symbolTable[tok[0].substr(0, tok[0].size() - 1)] = locationCounter;
        locationCounter += 4;
    }
}

void EnsambladorIA32::processLabel(const string& label) {
    string l = label.substr(0, label.size() - 1);
    symbolTable[l] = locationCounter;
}

void EnsambladorIA32::generateInstruction(const vector<string>& t) {
    string m = t[0];
    if (m == "mov") genMOV(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "add") genADD(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "sub") genSUB(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "cmp") genCMP(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "xor") genXOR(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "and") genAND(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "or") genOR(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "imul") genIMUL(parseOperand(t[1]), parseOperand(t[2]));
    if (m == "idiv") genIDIV(parseOperand(t[1]));
    if (m == "jmp") genJMP(t[1]);
    if (m == "je") genJE(t[1]);
    if (m == "jne") genJNE(t[1]);
    if (m == "jle") genJLE(t[1]);
    if (m == "call") genCALL(t[1]);
    if (m == "ret") genRET();
    if (m == "int") genINT(stoi(t[1]));
}

void EnsambladorIA32::processLine(const string& line) {
    string trimmed = line;
    trimmed.erase(remove(trimmed.begin(), trimmed.end(), ','), trimmed.end());
    vector<string> tok = tokenize(trimmed);
    if (tok.empty()) return;
    if (tok[0].back() == ':') { processLabel(tok[0]); return; }
    if (tok[0] == "section" || tok[0] == "global" || tok.size() >= 3 && tok[1] == "dd") {
        processDirective(tok);
        return;
    }
    generateInstruction(tok);
}

void EnsambladorIA32::assemble(const string& filename) {
    ifstream in(filename);
    string line;
    while (getline(in, line)) processLine(line);
    patchPending();
    writeOutputs();
}

void EnsambladorIA32::writeOutputs() {
    ofstream hex("programa.hex");
    for (auto b : code)
        hex << hex << (int)b << " ";
    ofstream sym("simbolos.txt");
    for (auto& p : symbolTable)
        sym << p.first << " = " << p.second << "\n";
    ofstream ref("referencias.txt");
    for (auto& p : pending)
        ref << p.label << " pos " << p.position << "\n";
}
