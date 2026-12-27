"""Reviewed independently of the executable catalog and schemas."""
SCALARS = ["+", "-", "*", "/", "sqrt", "^", "square", "root", "ln", "log", "logx", "exp", "ten", "abs", "neg", "inv", "fact", "pi", "euler", "sin", "cos", "tan", "asin", "acos", "atan", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh", "comb", "perm"]
TOOLS = ["calculate", "list_operations", "calculate_quantity", "calculate_exact", "calculate_vector", "calculate_matrix", "calculate_complex", "calculate_statistics"]
OPERATIONS = {
    "calculate_complex": ["+", "-", "*", "/"],
    "calculate_statistics": ["mean", "median", "var", "sdev", "utpn"],
    "calculate": SCALARS,
    "calculate_quantity": ["convert", "*"],
    "calculate_exact": ["+", "-", "*", "/"],
    "calculate_vector": ["abs", "dot", "+", "-"],
    "calculate_matrix": ["egvl", "det", "*", "+", "-", "inv", "/"],
}
