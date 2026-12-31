// Print the decompiled C of the functions containing the given hex addresses.
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;

public class Decompile extends GhidraScript {
    @Override
    public void run() throws Exception {
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        for (String arg : getScriptArgs()) {
            Function f = getFunctionContaining(toAddr(Long.parseLong(arg, 16)));
            if (f == null) {
                println("no function at " + arg);
                continue;
            }
            var result = decompiler.decompileFunction(f, 120, monitor);
            println("=== " + f.getEntryPoint() + "\n" + (result.decompileCompleted()
                    ? result.getDecompiledFunction().getC() : result.getErrorMessage()));
        }
        decompiler.dispose();
    }
}
