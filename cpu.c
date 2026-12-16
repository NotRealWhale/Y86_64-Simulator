#include "cpu_common.h"


void fetch(CPU *cpu)
{
    //读取操作码字节
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);  //类别
    cpu->ifun = (int)(byte0 & 15);  //是否有效

    int valid;
    switch (cpu->icode) {
    case I_HALT: case I_NOP: case I_IRMOVQ:
    case I_RMMOVQ: case I_MRMOVQ: case I_PUSHQ: case I_POPQ:
    case I_CALL: case I_RET:
        valid = (cpu->ifun == 0);
        break;
    case I_ALU:
        valid = (cpu->ifun <= 3);
        break;
    case I_JMP: case I_RRMOVQ:
        valid = (cpu->ifun <= 6);
        break;
    default:
        valid = 0;
        break;
    }
    if (!valid) {
        cpu->stat = INS;
        return;
    }
    if (cpu->icode == I_HALT) {
        cpu->stat = HLT;
        return;
    }

    //valC 立即数？偏移？调用跳转目标
    cpu->rA = cpu->rB = RNONE;
    cpu->valC = 0;
    cpu->valP = cpu->pc + 1;
    // nop ret 无显示寄存器 or 立即数，无需额外补字节
    if (cpu->icode == I_NOP || cpu->icode == I_RET) return;
    // jXX call无寄存器字节，补 8字节 的目标地址
    if (cpu->icode == I_JMP || cpu->icode == I_CALL) {
        cpu->valC = read_mem(cpu, cpu->pc + 1, 8);
        if (cpu->stat != AOK) return;
        cpu->valP = cpu->pc + 9;
        return;
    }

    //其他指令都有寄存器编码字节。
    // irmovq：rA必须是 RNONE/F  pushq/popq：rB必须是 RNONE/F
    //其他指令 rA and rB都是有效值
    uint64_t reg_byte = read_mem(cpu, cpu->pc + 1, 1);
    if (cpu->stat != AOK) return;
    cpu->rA = (int)(reg_byte >> 4);
    cpu->rB = (int)(reg_byte & 15);
    if (cpu->icode == I_PUSHQ || cpu->icode == I_POPQ) {
        if (cpu->rA == RNONE || cpu->rB != RNONE) {
            cpu->stat = INS;
            return;
        }
    } else if (cpu->rB == RNONE ||
        (cpu->icode == I_IRMOVQ && cpu->rA != RNONE) ||
        (cpu->icode != I_IRMOVQ && cpu->rA == RNONE)) {
        cpu->stat = INS;
        return;
    }

    // rrmovq/ALU 只有前两个字节 无立即数 清除暂存值
    cpu->valC = 0;
    cpu->valP = cpu->pc + 2;
    if (cpu->icode == I_IRMOVQ || cpu->icode == I_RMMOVQ ||
        cpu->icode == I_MRMOVQ) {
        // 这三个指令 8字节存放 立即数 or 内存地址偏移量
        cpu->valC = read_mem(cpu, cpu->pc + 2, 8);
        if (cpu->stat != AOK) return;
        cpu->valP = cpu->pc + 10;
    }
}

// decode 主要负责读取旧寄存器值
void decode(CPU *cpu)
{
    // irmovq 的数据来自指令 不需要读取源寄存器
    cpu->valA = 0;
    cpu->valB = 0;
    // rrmovq/ALU 都读取源寄存器  rA表示寄存器编号
    // 读出的valA 传给目标寄存器 or 作为运算输入 or将来写入内存/栈内存
    if (cpu->icode == I_RRMOVQ || cpu->icode == I_ALU ||
        cpu->icode == I_RMMOVQ || cpu->icode == I_PUSHQ)
        cpu->valA = cpu->reg[cpu->rA];
    // popq/ret 从旧栈顶读数据, 把旧 RSP 存到 valA
    // valA: 后面从哪里读内存
    if (cpu->icode == I_POPQ || cpu->icode == I_RET)
        cpu->valA = cpu->reg[RSP];
    // ALU读取目标旧值  rmmovq/mrmovq 读取基址寄存器
    if (cpu->icode == I_ALU || cpu->icode == I_RMMOVQ ||
        cpu->icode == I_MRMOVQ)
        cpu->valB = cpu->reg[cpu->rB];
    // pushq/popq/call/ret 需要计算新栈指针, 把旧 RSP 保存到 valB
    // valB: 后面用它计算新栈指针
    if (cpu->icode == I_PUSHQ || cpu->icode == I_POPQ ||
        cpu->icode == I_CALL || cpu->icode == I_RET)
        cpu->valB = cpu->reg[RSP];
}

void execute(CPU *cpu)
{
    // 需要进行运算
    if (cpu->icode == I_ALU) {
        // 四种case四种运算 取首位判断溢出
        switch (cpu->ifun) {
        case 0:
            cpu->valE = cpu->valB + cpu->valA;
            break;
        case 1:
            cpu->valE = cpu->valB - cpu->valA;
            break;
        case 2:
            cpu->valE = cpu->valB & cpu->valA;
            break;
        case 3:
            cpu->valE = cpu->valB ^ cpu->valA;
            break;
        }
        cpu->zf = (cpu->valE == 0);
        cpu->sf = (int)(cpu->valE >> 63);
        int signA = (int)(cpu->valA >> 63);
        int signB = (int)(cpu->valB >> 63);
        if (cpu->ifun == 0)
            // 加法溢出 同号 and 结果首位异号
            cpu->of = (signA == signB && cpu->sf != signB);
        else if (cpu->ifun == 1)
            // 减法溢出 异号 and 被减数与结果异号
            cpu->of = (signA != signB && cpu->sf != signB);
        else
            // of清零
            cpu->of = 0;
    } else if (cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ)
        // 算出有效地址但实际不改不更新
        cpu->valE = cpu->valB + cpu->valC;
    else if (cpu->icode == I_PUSHQ || cpu->icode == I_CALL)
        cpu->valE = cpu->valB - 8;
    else if (cpu->icode == I_POPQ || cpu->icode == I_RET)
        cpu->valE = cpu->valB + 8;
    else if (cpu->icode == I_RRMOVQ)
        cpu->valE = cpu->valA;
    else
        cpu->valE = cpu->valC;
    // 对于条件跳转类 判断条件是否成立
    cpu->cnd = (cpu->icode == I_JMP || cpu->icode == I_RRMOVQ)
        ? check_cond(cpu, cpu->ifun) : 0;
}

void memory_stage(CPU *cpu)
{
    cpu->valM = 0;
    if (cpu->icode == I_RMMOVQ || cpu->icode == I_PUSHQ)
        // 把源寄存器中提供的数据值valA 写入 从地址valE开始的8字节
        write_mem(cpu, cpu->valE, 8, cpu->valA);
    else if (cpu->icode == I_MRMOVQ)
        // 从 valE 开始读8字节放入valM
        cpu->valM = read_mem(cpu, cpu->valE, 8);
    else if (cpu->icode == I_POPQ || cpu->icode == I_RET)
        cpu->valM = read_mem(cpu, cpu->valA, 8);
    else if (cpu->icode == I_CALL)
        // call虽然也要写入但是写入内容不同所以不和rmmovq or pushq一起处理
        // 把顺序返回地址写进新栈顶
        write_mem(cpu, cpu->valE, 8, cpu->valP);
}

void write_back(CPU *cpu)
{
    // valE写入 rB
    if (cpu->icode == I_IRMOVQ || cpu->icode == I_ALU ||
        (cpu->icode == I_RRMOVQ && cpu->cnd))
        cpu->reg[cpu->rB] = cpu->valE;
    else if (cpu->icode == I_MRMOVQ)
        // valM 写入 目的寄存器rA
        cpu->reg[cpu->rA] = cpu->valM;
    //四个栈操作 valE写入RSP + popq写入指定寄存器
    if (cpu->icode == I_PUSHQ || cpu->icode == I_POPQ ||
        cpu->icode == I_CALL || cpu->icode == I_RET)
        cpu->reg[RSP] = cpu->valE;
    if (cpu->icode == I_POPQ)
        cpu->reg[cpu->rA] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    // 从valC指令中目标地址 valM栈中读出返回地址 valP算出的下个地址中选择
    if (cpu->icode == I_CALL || (cpu->icode == I_JMP && cpu->cnd))
        cpu->pc = cpu->valC;
    else if (cpu->icode == I_RET)
        cpu->pc = cpu->valM;
    else
        cpu->pc = cpu->valP;
}
