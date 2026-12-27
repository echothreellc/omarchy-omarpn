"""Reviewed independently of the executable catalog and schemas."""
SCALARS = ["+", "-", "*", "/", "sqrt", "^", "ln", "log", "pi", "euler", "sin", "cos", "tan"]
TOOLS = ["calculate", "list_operations", "calculate_quantity", "calculate_exact", "calculate_vector", "calculate_matrix"]
OPERATIONS = {
    "calculate": SCALARS,
    "calculate_quantity": ["convert", "*"],
    "calculate_exact": ["+", "-", "*", "/"],
    "calculate_vector": ["abs", "dot"],
    "calculate_matrix": ["egvl", "det", "*"],
}
