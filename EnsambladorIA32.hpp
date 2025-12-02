#ifndef ENSAMBLADOR_IA32_HPP
#define ENSAMBLADOR_IA32_HPP

#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

using namespace std;

// ENUM: REGISTROS IA-32
enum class Reg32 {
    EAX, EBX, ECX, EDX,
    ESI, EDI, EBP, ESP,
    NONE
};

// Convierte un string a un registro IA-32
Reg32 parseRegister(const string &reg);

// TIPOS DE OPERANDOS
enum class OperandType {
    REG,
    IMM,
    MEM,
    LABEL,
    NONE
};

// Estructura para describir un operando analizado
struct Operand {
    OperandType type = OperandType::NONE;
    Reg32 reg = Reg32::NONE;
    int32_t imm = 0;
    string label;     // para etiquetas y variables
    Reg32 base = Reg32::NONE;   // [base + index*scale + disp]
    Reg32 index = Reg32::NONE;
    int scale = 1;
    int disp = 0;
};

// REFERENCIAS PENDIENTES (SALTOS POR CALCULAR)
struct PendingRef {
    string label;
    int position;
    int instr_size;
};

// CLASE PRINCIPAL DEL ENSAMBLADOR
class EnsambladorIA32 {
private:
    vector<uint8_t> code; // código máquina final
    unordered_map<string, int> symbolTable;
    vector<PendingRef> pending;

    string currentSection = "";
    int locationCounter = 0;

    // PARSER
    vector<string> tokenize(const string &line);
    Operand parseOperand(const string &tok);
    bool isRegister(const string& s);

    // GENERACIÓN DE BYTES IA-32
    void emit(uint8_t b);
    void emit32(int32_t v);
    void patchPending();

    // OPCODES
    void genMOV(const Operand &dst, const Operand &src);
    void genADD(const Operand &dst, const Operand &src);
    void genSUB(const Operand &dst, const Operand &src);
    void genCMP(const Operand &dst, const Operand &src);

    void genXOR(const Operand &dst, const Operand &src);
    void genAND(const Operand &dst, const Operand &src);
    void genOR(const Operand &dst, const Operand &src);

    void genIMUL(const Operand &dst, const Operand &src);
    void genIDIV(const Operand &src);

    void genJMP(const string &label);
    void genJE(const string &label);
    void genJNE(const string &label);
    void genJLE(const string &label);

    void genCALL(const string &label);
    void genRET();
    void genINT(int imm);

    // Utilidades ModR/M y SIB
    void emitModRM_Reg_Reg(Reg32 dst, Reg32 src);
    void emitModRM_Reg_Mem(Reg32 reg, const Operand &mem);
    void emitModRM_Mem_Reg(const Operand &mem, Reg32 reg);
    void emitSIB(Reg32 base, Reg32 index, int scale);

    // PROCESO PRINCIPAL
    void processLine(const string &line);
    void processDirective(const vector<string>& tok);
    void processLabel(const string &label);

    void generateInstruction(const vector<string>& tok);

public:
    EnsambladorIA32();

    void assemble(const string &filename);
    void writeOutputs();
};

#endif

