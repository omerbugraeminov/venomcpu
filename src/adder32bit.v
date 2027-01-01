// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

module adder32bit(
    input [31:0] a,
    input [31:0] b,
    input cin,
    output [31:0] sum,
    output cout
    );
    assign {cout, sum} = a+b+cin;
endmodule
