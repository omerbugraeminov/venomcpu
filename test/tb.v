// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

// riscv-tests testbench: a test ends by writing to "tohost" (1 = pass)
module tb;
    reg clk = 0;
    reg reset = 1;
    integer cycles = 0;
    integer k;
    reg [31:0] tohost;

    datapath dp(
        .clk(clk),
        .reset(reset),
        .start(1'b0),
        .r1(),
        .ubusy(1'b0),
        .usend(),
        .udata(),
        .rxdata(8'd0),
        .rxready(1'b0),
        .rxclear()
    );

    always #5 clk = ~clk;

    initial begin
        if(!$value$plusargs("TOHOST=%h", tohost)) begin
            $display("FAIL no TOHOST given");
            $finish;
        end
        // an empty return-address stack would put x into the pc
        for(k = 0; k < 16; k = k + 1)
            dp.ras.stack[k] = 0;
        #22 reset = 0;
    end

    always @(posedge clk) begin
        cycles = cycles + 1;
        if(!reset && dp.lsu.wrtenable && dp.lsu.address == tohost) begin
            if(dp.lsu.wrtdata == 1)
                $display("PASS %0d cycles", cycles);
            else
                $display("FAIL test %0d", dp.lsu.wrtdata >> 1);
            $finish;
        end
        if(cycles > 200000) begin
            $display("TIMEOUT");
            $finish;
        end
    end
endmodule
