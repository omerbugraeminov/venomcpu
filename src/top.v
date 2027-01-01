// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

module top(
    input clk,
    input btn,
    output [5:0] led,
    output tx,
    input rx
    );
    wire [7:0] r1;
    wire [7:0] udata;
    wire usend;
    wire ubusy;
    wire [7:0] rxdata;
    wire rxready;
    wire rxclear;
    wire cpuclk;

    // 27 MHz -> 91.8MHz
    Gowin_rPLL pll(
        .clkout(cpuclk),
        .clkin(clk)
    );

    datapath cpu(
    .clk(cpuclk),
    .start(1'b0),
    .reset(btn),
    .r1(r1),
    .ubusy(ubusy),
    .usend(usend),
    .udata(udata),
    .rxdata(rxdata),
    .rxready(rxready),
    .rxclear(rxclear)
);
    uarttx uarttx(
    .clk(cpuclk),
    .reset(btn),
    .send(usend),
    .data(udata),
    .tx(tx),
    .busy(ubusy)
);
    uartrx uartrx(
    .clk(cpuclk),
    .reset(btn),
    .rx(rx),
    .clear(rxclear),
    .data(rxdata),
    .ready(rxready)
);
    assign led = ~r1[5:0];

endmodule

