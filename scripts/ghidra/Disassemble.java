// Templar: No Misgivings - headless Ghidra script (GPL-3.0-or-later, see LICENSE).
// Disassembles N instructions from ADDR: -postScript Disassemble.java ADDR N
//@category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
public class Disassemble extends GhidraScript {
    public void run() throws Exception {
        String[] a = getScriptArgs();
        Address s = currentProgram.getAddressFactory().getAddress(a[0]);
        int n = Integer.parseInt(a[1]);
        Instruction ins = getInstructionAt(s); if (ins==null) ins = getInstructionAfter(s);
        for (int i=0;i<n && ins!=null;i++) { println("DIS " + ins.getAddress() + " " + ins); ins = ins.getNext(); }
    }
}
