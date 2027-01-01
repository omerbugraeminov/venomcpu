// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

module alu(
    input [31:0] a,
    input [31:0] b,
    input [5:0] op,
    input clk,
    input reset,
    input start,
    output reg done,
    output reg ispoly,
    output reg [31:0] result,
    input [9:0] fastsel,
    input poly
    );
    `include "aluopcodes.vh"
    wire isslow;
    assign isslow = (op >= ALUSH1ADD);
    reg [31:0] sa;
    reg [31:0] sb;
    wire addcout;
    wire [31:0] addresult;
    reg isasmallb;
    reg isasmallbs;//işaretli
    always @(posedge clk) begin
        if($signed(a)<$signed(b))
            isasmallbs <= 1;
        else
            isasmallbs <= 0;
        if(a<b)
            isasmallb <= 1;
        else 
            isasmallb <= 0;
    end
        
    adder32bit adder(
    .a(a),
    .b(b),
    .cin(1'b0),
    .sum(addresult),
    .cout(addcout)
    );
    wire [31:0] diff;
    wire subcout;
    sub32bit sub(
    .a(a),
    .b(b),
    .cout(subcout),
    .diff(diff)
    );
    wire [63:0] multresult;
    wire muldone;
    mul32bit mult(
    .a(a),
    .b(b),
    .clk(clk),
    .reset(reset),
    .start(start),
    .result(multresult),
    .done(muldone),
    .aluop(op)
    );
    wire [31:0] quotient;
    wire [31:0] divresult;
    wire divdone;
    div32bit div(
    .a(a),
    .b(b),
    .reset(reset),
    .clk(clk),
    .start(start),
    .quotient(quotient),
    .remainder(divresult),
    .done(divdone),
    .aluop(op)
    );
    reg runmul;
    reg rundiv;
    reg [5:0] clzv, ctzv, cpopv;
    reg [31:0] slowres;
    reg [31:0] slowreg;
    reg slowdone;
    always @(posedge clk) begin
        slowreg <= slowres;
        slowdone <= !start;
    end
    reg [31:0] polyres;
    reg [31:0] fastres;
    integer i, j, k;

    always @(posedge clk) begin
        if(reset) begin
            rundiv <= 0;
            runmul <= 0;
        end
        if(start) begin
            runmul <= (op<=6'd13 && op>=6'd10);
            rundiv <= (op<=6'd17 && op>=6'd14);
        end
    end
    
    always @(*) begin

    fastres = ({32{fastsel[ALUADD]}} & addresult) |
              ({32{fastsel[ALUSUB]}} & diff) |
              ({32{fastsel[ALUXOR]}} & (a^b)) |
              ({32{fastsel[ALUAND]}} & (a&b)) |
              ({32{fastsel[ALUOR]}}  & (a|b)) |
              ({32{fastsel[ALUSLL]}} & (a<<b[4:0])) |
              ({32{fastsel[ALUSRL]}} & (a>>b[4:0])) |
              ({32{fastsel[ALUSRA]}} & $unsigned($signed(a) >>> b[4:0])) |
              ({32{fastsel[ALUSLT]}} & (($signed(a) < $signed(b)) ? 32'd1 : 32'd0)) |
              ({32{fastsel[ALUSLTU]}} & ((a<b)) ? 32'd1:32'd0);

    end
    always @(*) begin

    slowres = 32'd0;
    case(op)
    ALUSH1ADD: slowres = (sa << 1) + sb;
    ALUSH2ADD: slowres = (sa << 2)+ sb;
    ALUSH3ADD: slowres = (sa << 3) + sb;
    ALUBSET: slowres = sa | (1<< sb[4:0]);
    ALUBCLR: slowres = sa & ~(1 << sb[4:0]);
    ALUBINV: slowres = sa ^(1 << sb[4:0]);
    ALUBEXT: slowres = (sa >> sb[4:0]) &1;
    ALUANDN: slowres = sa & (~sb);
    ALUORN: slowres = sa|~sb;
    ALUXNOR: slowres = ~(sa^sb);
    ALUMIN: slowres = isasmallbs ? sa:sb;
    ALUMINU: slowres = isasmallb ? sa:sb;
    ALUMAX: slowres = isasmallbs ? sb:sa;
    ALUMAXU: slowres = isasmallb ? sb:sa;
    ALUZEXTH: slowres = {16'd0, sa[15:0]};
    ALUROL: slowres = (sa << sb[4:0]) | (sa>>(32-sb[4:0]));
    ALUROR: slowres = (sa >> sb[4:0])|  (sa<<(32-sb[4:0]));
    ALURORI: slowres = (sa >> sb[4:0])|  (sa<<(32-sb[4:0]));
    ALUREV8: slowres = {sa[7:0], sa[15:8], sa[23:16], sa[31:24]};
    ALUORCB: slowres = {{8{|sa[31:24]}}, {8{|sa[23:16]}}, {8{|sa[15:8]}}, {8{|sa[7:0]}}};
    ALUSEXTH: slowres = {{16{sa[15]}}, sa[15:0]};
    ALUSEXTB: slowres = {{24{sa[7]}}, sa[7:0]}; 
    ALUCLZ: slowres = {26'd0, clzv};
    ALUCTZ: slowres = {26'd0, ctzv};
    ALUCPOP: slowres = {26'd0, cpopv};
    endcase
    end
    always @(posedge clk) begin
        if(start) begin
            sa <= a;
            sb <= b;
        end
    end
        always @(*) begin
        if (op>= ALUMUL && op <= ALUREMU || isslow)
        ispoly = 1'b1;
        else
        ispoly = 1'b0;
       end    
        always @(*) begin
            cpopv = 0;
            for(i=0;i<32;i=i+1)
                cpopv = cpopv + sa[i];
        end
        always @(*) begin
            clzv = 32;
            for(j=0;j<32;j=j+1)
                if(sa[j]) clzv = 31 - j;
        end
        always @(*) begin
            ctzv = 32;
            for(k=31;k>=0;k=k-1)
                if(sa[k]) ctzv = k;
        end
    always @(*) begin
        case(op)
            ALUMUL: polyres = multresult[31:0];
            ALUMULH, ALUMULHU, ALUMULHSU: polyres = multresult[63:32];
            ALUDIV, ALUDIVU: polyres = quotient;
            ALUREM, ALUREMU: polyres = divresult;
            default: polyres = slowreg;
        endcase
    end
    always @(*) begin
        result = fastres | ({32{poly}} & polyres);
    end
    always @(*) begin
        if(runmul)
            done = muldone;
        else if(rundiv)
            done = divdone;
        else
            done = slowdone;
    end
endmodule
    
    
    
