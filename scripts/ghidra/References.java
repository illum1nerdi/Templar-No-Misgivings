// Templar: No Misgivings - headless Ghidra helper (GPL-3.0-or-later).
// Usage: -postScript References.java ADDR...  prints "REF ADDR <- FROM in FUNC" for every
// reference to each address.
//@category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
public class References extends GhidraScript {
    public void run() throws Exception {
        for (String a : getScriptArgs()) {
            Address addr = currentProgram.getAddressFactory().getAddress(a);
            for (Reference r : getReferencesTo(addr)) {
                Function f = getFunctionContaining(r.getFromAddress());
                println("REF " + a + " <- " + r.getFromAddress() + " in " + (f==null?"?":f.getEntryPoint().toString()));
            }
        }
    }
}
