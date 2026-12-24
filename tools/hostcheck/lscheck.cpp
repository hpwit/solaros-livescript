// lscheck FILE.sc...: compiles scripts on the computer with the names the
// SolarOS module gives them
// (bindings.inc, from adapter/*.cpp by gen_bindings.py), as the board's
// `livescript check` does; one process per script.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include "script_executable.h"
#include "binding.h"
#include "script_ui.h"
#include "script_net.h"

static void stand_in() {}
static uint8_t stand_in_data[1 << 16];

static void bindAll()
{
#include "bindings.inc"
    registerUiBuiltins();
    registerNetworkBuiltins();
}

int main(int argc, char **argv)
{
    int bad = 0;
    for (int i = 1; i < argc; i++)
    {
        FILE *f = fopen(argv[i], "rb");
        if (f == NULL) { printf("%s: cannot read\n", argv[i]); bad++; continue; }
        std::string text;
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
        fclose(f);
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0)
        {
            freopen("/dev/null", "w", stderr);
            bindAll();
            uint32_t size = 0;
            int saved = dup(1);
            FILE *quiet = freopen("/dev/null", "w", stdout);
            (void)quiet;
            uint8_t *bin = parseScriptToBinary(text.c_str(), &size);
            fflush(stdout);
            dup2(saved, 1);
            if (bin != NULL)
            {
                // the names it uses from the module, as the board's loader looks for them
                FILE *q = freopen("/dev/null", "w", stdout);
                (void)q;
                ScriptExecutable exec = createExecutableFromBuffer(bin, size);
                fflush(stdout);
                dup2(saved, 1);
                if (!exec.isExeExists())
                {
                    printf("%s: does not load: %s\n", argv[i], lastLoadError());
                    fflush(stdout);
                    _exit(1);
                }
                printf("%s: no error, %u bytes\n", argv[i], (unsigned)size);
                fflush(stdout);
                _exit(0);
            }
            const CompileError &e = lastCompileError();
            printf("%s: line %d: %s\n    %s\n", argv[i], e.line, e.message, e.sourceLine);
            fflush(stdout);
            _exit(1);
        }
        int status = 0;
        waitpid(pid, &status, 0);
        if (!WIFEXITED(status)) { printf("%s: the compiler crashed\n", argv[i]); bad++; }
        else if (WEXITSTATUS(status) != 0) bad++;
    }
    return bad != 0;
}
