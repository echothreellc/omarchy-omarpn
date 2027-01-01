"""Reviewed independently of the executable catalog and schemas."""
SCALARS = ["+", "-", "*", "/", "sqrt", "^", "square", "root", "ln", "log", "logx", "exp", "ten", "abs", "neg", "inv", "fact", "pi", "euler", "sin", "cos", "tan", "asin", "acos", "atan", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh", "comb", "perm"]
TOOLS = ["calculate_rpn", "list_operations", "calculate_quantity", "calculate_exact", "calculate_vector", "calculate_matrix", "calculate_complex", "calculate_statistics",
         "calculate_complex_vector", "calculate_complex_matrix", "calculate_algebraic", "calculate_functional"]
OPERATIONS = {
    "calculate_complex_vector": ["abs", "conj", "dot", "cross", "+", "-"],
    "calculate_complex_matrix": ["conj", "trn", "+", "-", "*", "det", "inv", "/", "lsq"],
    "calculate_complex": ["+", "-", "*", "/"],
    "calculate_statistics": ["mean", "median", "var", "sdev", "utpn"],
    "calculate_rpn": SCALARS,
    "calculate_quantity": ["convert", "*"],
    "calculate_exact": ["+", "-", "*", "/"],
    "calculate_vector": ["abs", "dot", "+", "-"],
    "calculate_matrix": ["egvl", "det", "*", "+", "-", "inv", "/"],
}
