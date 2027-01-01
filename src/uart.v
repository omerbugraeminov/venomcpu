// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

module uarttx#(
    parameter CLKSPERBIT = 111
    )(
    input clk,
    input reset,
    input send,
    input [7:0]data,
    output reg tx,
    output reg busy
    );
    reg [9:0] cargo;
    reg [10:0] clkcount;
    reg [3:0] bitcount;
    always @(posedge clk) begin
        if(reset) begin
            tx <= 1;
            bitcount <= 4'd0;
            clkcount <= 10'd0;
            cargo <= 10'd0;
            busy <= 0;
        end
        else if(!busy) begin
            tx <= 1;
            if(send) begin
                cargo <= {1'd1, data, 1'd0};
                busy <= 1;
                clkcount <= 0;
                bitcount <= 0;
            end
        end
        else if(busy) begin
            tx <= cargo[0];
            if (clkcount == CLKSPERBIT - 1) begin
                clkcount <= 0;
                cargo <= cargo >> 1;
                bitcount <= bitcount + 1;
                if(bitcount == 9) begin
                    busy <= 0;
                end
            end
            else 
                clkcount <= clkcount + 1;
        end
    end
endmodule
            
module uartrx#(parameter CLKSPERBIT = 111)(
    input rx,
    input reset,
    input clk,
    input clear,
    output reg [7:0]data,
    output reg ready
    );
    reg rx1;
    reg rx2;
    reg [1:0]state;
    reg [10:0]clkcount;
    reg [2:0] bitcount;
    reg [7:0] shift;
    always @(posedge clk) begin
        rx1 <= rx;
        rx2 <= rx1;
    end
    localparam IDLE  = 2'd0;
    localparam START = 2'd1;
    localparam DATA  = 2'd2;
    localparam STOP  = 2'd3;
    always @(posedge clk) begin
        if (reset) begin
            state    <= IDLE;
            clkcount <= 0;
            bitcount <= 0;
            shift    <= 0;
            data     <= 0;
            ready    <= 0;
        end
        else begin
            if (clear)
                ready <= 0;
            case (state)
                IDLE: begin
                    clkcount <= 0;
                    bitcount <= 0;
                    if (rx2 == 0)
                        state <= START;
                end
                START: begin
                    if (clkcount == CLKSPERBIT/2 - 1) begin
                        clkcount <= 0;
                        if (rx2 == 0) state <= DATA;
                        else          state <= IDLE;
                    end
                    else
                        clkcount <= clkcount + 1;
                end
                DATA: begin
                    if (clkcount == CLKSPERBIT - 1) begin
                        clkcount <= 0;
                        shift    <= {rx2, shift[7:1]};
                        bitcount <= bitcount + 1;
                        if (bitcount == 7) state <= STOP;
                    end
                    else 
                        clkcount <= clkcount + 1;
                end
                STOP: begin
                    if (clkcount == CLKSPERBIT - 1) begin
                        clkcount <= 0;
                        if (rx2 == 1) begin
                            data  <= shift;
                            ready <= 1;
                        end
                        state <= IDLE;
                    end
                    else 
                        clkcount <= clkcount + 1;
                end
            endcase
        end
    end
endmodule




