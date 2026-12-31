// Name functions from map.tsv, then decompile every function of .text into one file per
// 64 KiB of address space. Arguments: map.tsv, output directory.
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.decompiler.parallel.DecompileConfigurer;
import ghidra.app.decompiler.parallel.DecompilerCallback;
import ghidra.app.decompiler.parallel.ParallelDecompiler;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;
import ghidra.util.task.TaskMonitor;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

public class DecompileAll extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        for (String line : Files.readAllLines(Path.of(args[0]))) {
            String[] c = line.split("\t", -1);
            if (c.length < 5 || c[4].isEmpty() || c[0].equals("address") || c[3].equals("string")
                    || c[4].startsWith("uses ") || c[4].startsWith("calls ")) {
                continue;
            }
            Function f = getFunctionAt(toAddr(Long.parseLong(c[0], 16)));
            if (f != null) {
                String name = c[4].replaceAll("[^A-Za-z0-9_:.]", "_").replace("::", "__")
                        .replace('.', '_');
                f.setName(name + "_" + c[0], SourceType.USER_DEFINED);
            }
        }
        List<Function> functions = new ArrayList<>();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            long a = f.getEntryPoint().getOffset();
            if (a >= 0x02000000L && a < 0x03000000L) {
                functions.add(f);
            }
        }
        DecompileConfigurer configure = d -> d.setOptions(new DecompileOptions());
        DecompilerCallback<String[]> callback =
                new DecompilerCallback<>(currentProgram, configure) {
                    @Override
                    public String[] process(DecompileResults r, TaskMonitor m) {
                        String entry = r.getFunction().getEntryPoint().toString();
                        String body = r.decompileCompleted()
                                ? r.getDecompiledFunction().getC()
                                : "/* " + r.getErrorMessage() + " */\n";
                        return new String[] {entry,
                            "//=== " + entry + " " + r.getFunction().getName() + "\n" + body};
                    }
                };
        Map<String, String> text = new TreeMap<>();
        for (String[] r : ParallelDecompiler.decompileFunctions(callback, functions, monitor)) {
            if (r != null) {
                text.put(r[0], r[1]);
            }
        }
        callback.dispose();
        Path out = Path.of(args[1]);
        Files.createDirectories(out);
        PrintWriter w = null;
        String block = "";
        for (Map.Entry<String, String> e : text.entrySet()) {
            String b = e.getKey().substring(0, 4);
            if (!b.equals(block)) {
                if (w != null) {
                    w.close();
                }
                block = b;
                w = new PrintWriter(out.resolve(b + ".c").toFile());
            }
            w.print(e.getValue());
        }
        if (w != null) {
            w.close();
        }
        println("decompiled " + text.size() + " of " + functions.size());
    }
}
