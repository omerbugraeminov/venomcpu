// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

module ras(
    input clk,
    input reset,
    input push,
    input pop,
    input [31:0]pushaddr,
    output [31:0] pred
    );
    reg [31:0] stack [0:15];
    reg [3:0] ptr;
    wire [3:0]nextptr;
    assign nextptr = ptr +1;
    assign pred = stack[ptr];
    always @(posedge clk) begin
        if(reset)
            ptr <= 0;
        else if(push) begin
            ptr <= nextptr;
            stack[nextptr] <= pushaddr;
        end
        else if(pop) 
            ptr <= ptr -1;
    end
endmodule
            
    
    