// Create functions at the hex addresses listed, one per line, in the file named by the
// first argument.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import java.nio.file.Files;
import java.nio.file.Path;

public class SeedFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        int made = 0;
        for (String line : Files.readAllLines(Path.of(getScriptArgs()[0]))) {
            Address a = toAddr(Long.parseLong(line.strip(), 16));
            if (getFunctionContaining(a) != null) {
                continue;
            }
            disassemble(a);
            if (createFunction(a, null) != null) {
                made++;
            }
        }
        println("created " + made);
    }
}
