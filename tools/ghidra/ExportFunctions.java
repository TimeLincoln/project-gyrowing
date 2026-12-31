// Write every function's entry and size to the file named by the first argument.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import java.io.PrintWriter;

public class ExportFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        try (PrintWriter out = new PrintWriter(getScriptArgs()[0])) {
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                out.printf("%08x\t%d\t%s%n", f.getEntryPoint().getOffset(),
                        f.getBody().getNumAddresses(), f.getName());
            }
        }
    }
}
