// Templar: No Misgivings - headless Ghidra script (GPL-3.0-or-later, see LICENSE).
// Decompiles functions to a text file:
//   analyzeHeadless ... -postScript DecompileTo.java OUT_FILE ADDR [ADDR...]
// ADDR is Ghidra's address (e.g. 10e8:2cfa); the function containing it is decompiled.
// Output: "==== ADDR NAME @ ENTRY" then the C, for each address.
//@category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;

public class DecompileTo extends GhidraScript {
    public void run() throws Exception {
        String[] args = getScriptArgs();
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        try (PrintWriter out = new PrintWriter(new FileWriter(args[0]))) {
            for (int i = 1; i < args.length; i++) {
                Address addr = currentProgram.getAddressFactory().getAddress(args[i]);
                Function f = addr == null ? null : getFunctionContaining(addr);
                if (f == null && addr != null)
                    f = createFunction(addr, null);
                if (f == null) {
                    out.println("==== " + args[i] + " (no function)");
                    continue;
                }
                DecompileResults r = di.decompileFunction(f, 120, monitor);
                out.println("==== " + args[i] + " " + f.getName() + " @ " + f.getEntryPoint());
                out.println(r.getDecompiledFunction() != null ? r.getDecompiledFunction().getC() : r.getErrorMessage());
            }
        }
    }
}
