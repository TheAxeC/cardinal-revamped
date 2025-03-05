#include "debug.h"

#include "opcode.h"

#include <iostream>
#include <iomanip>

namespace Sigil {

void Debug::dumbCode(ObjFn& fn) {
    Bytecode& code = fn.getCode();
    LineArray& lines = fn.getSourceLines();
    for(u16 i = 0; i < code.size(); i++) {
        auto readShort = [&code, &i]() -> u16 { 
            i += 2;
            return (code[i-1] << 8) | code[i]; 
        };

        u8 au = code[i];
        if (au > static_cast<u8>(Opcode::END)) {
            std::cout << "UNKNOWN! [" << au << "]" << std::endl;
            continue;
        }

        std::cout << std::setw(4) << std::setfill('0') << i << "  ";
        if (i > 0 && lines[i] == lines[i - 1]) {
            std::cout << "   | ";
        } else {
            std::cout << std::setw(4) << lines[i] << " ";
        }
        switch (static_cast<Opcode>(au)) {
            case Opcode::RETURN:
                std::cout << std::setw(Debug::s_opcodeWidth) << std::setfill(' ') << std::left << opcodeInfos[au].name << std::endl;
                break;
            case Opcode::CONSTANT: {
                u16 idx = readShort(); 
                std::cout << std::setw(Debug::s_opcodeWidth) << std::setfill(' ') << std::left << opcodeInfos[au].name << "  " << idx << " '" << "const" << "'" << std::endl;
                break;
            }
            default:
                std::cout << "Unknown opcode" << std::endl;
                break;
        }
    }
}

} // namespace 