s|^long _snd_vmask = 0;|long _snd_vmask = 0;\n\n/* lain-pc: the SPU's register block (0x1f801c00) is a plain array here */\nextern unsigned short gPortSpuRegs[];|
s|(unsigned short \*)SPU_REG_BASE|gPortSpuRegs|g
