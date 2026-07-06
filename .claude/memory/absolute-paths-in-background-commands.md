# Anchor every backgrounded or chained shell command with cd to an absolute path

A backgrounded commit-plus-verification chain failed with exit 128 because the shell's
working directory was still src/ from a prior compile, so "git add src/rlvk.h" matched
nothing and the entire verification silently never ran.
Apply: begin background commands with "cd /c/Developer/raylib &&" rather than assuming
the working directory.
