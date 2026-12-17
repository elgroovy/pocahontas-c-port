# Regions the sweep wrongly decoded as code (verified against ROM bytes: ASCII text / tables). Applied as data by annotations.py.
JUNK = [
 (0x11798, 0x12A28, "data_ui_text_and_tables", "ASCII help/menu text and tables (not code)"),
 (0x42A36, 0x42A44, "data_not_code_042A36", "Bytes mis-decoded as code by the sweep (ASCII/odd opcode density); not code."),
 (0x430DE, 0x430E4, "data_not_code_0430DE", "Bytes mis-decoded as code by the sweep (ASCII/odd opcode density); not code."),
 (0x5046E, 0x50480, "data_not_code_05046E", "Bytes mis-decoded as code by the sweep (ASCII/odd opcode density); not code."),
 (0x70BF6, 0x70BFE, "data_not_code_070BF6", "Bytes mis-decoded as code by the sweep (ASCII/odd opcode density); not code."),
 (0x7ACC4, 0x7ACCE, "data_not_code_07ACC4", "Bytes mis-decoded as code by the sweep (ASCII/odd opcode density); not code."),
]
