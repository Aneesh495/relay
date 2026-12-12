"""
CLI Runner for executing Relay BASIC programs with the Python Reference Engine.
"""

import argparse
import sys
try:
    from .lexer import Lexer
    from .parser import Parser
    from .interpreter import Interpreter
except (ImportError, ValueError):
    from tools.pyrelay.lexer import Lexer
    from tools.pyrelay.parser import Parser
    from tools.pyrelay.interpreter import Interpreter

def run_source(source: str) -> Interpreter:
    lexer = Lexer(source)
    tokens = lexer.tokenize()
    parser = Parser(tokens)
    ast = parser.parse()
    interp = Interpreter()
    interp.run(ast)
    return interp

def run_file(file_path: str) -> Interpreter:
    with open(file_path, "r", encoding="utf-8") as f:
        source = f.read()
    return run_source(source)

def main() -> int:
    parser = argparse.ArgumentParser(description="Run a BASIC program in the Relay reference engine.")
    parser.add_argument("source", metavar="source.bas", help="path to one BASIC source file")
    args = parser.parse_args()

    try:
        run_file(args.source)
    except Exception as e:
        print(f"Execution Error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
