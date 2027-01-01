// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

    localparam ALUADD = 6'd0;
    localparam ALUSUB = 6'd1;
    localparam ALUSLL = 6'd2;
    localparam ALUSRL =6'd3;
    localparam ALUSRA = 6'd4;
    localparam ALUSLT = 6'd5;
    localparam ALUSLTU = 6'd6;
    localparam ALUXOR = 6'd7;
    localparam ALUOR = 6'd8;
    localparam ALUAND = 6'd9;
    localparam ALUMUL = 6'd10;
    localparam ALUMULH = 6'd11;
    localparam ALUMULHSU = 6'd12;
    localparam ALUMULHU = 6'd13;
    localparam ALUDIV = 6'd14;
    localparam ALUDIVU = 6'd15;
    localparam ALUREM = 6'd16;
    localparam ALUREMU = 6'd17;
    localparam ALUSH1ADD = 6'd18;
    localparam ALUSH2ADD = 6'd19;
    localparam ALUSH3ADD = 6'd20;
    localparam ALUBSET = 6'd21;
    localparam ALUBCLR = 6'd22;
    localparam ALUBINV = 6'd23;
    localparam ALUBEXT = 6'd24;
    localparam ALUANDN = 6'd25;
    localparam ALUORN  = 6'd26;
    localparam ALUXNOR = 6'd27;
    localparam ALUMIN  = 6'd28;
    localparam ALUMINU = 6'd29;
    localparam ALUMAX  = 6'd30;
    localparam ALUMAXU = 6'd31;
    localparam ALUZEXTH= 6'd32;
    localparam ALUROL  = 6'd33;
    localparam ALUROR  = 6'd34;
    localparam ALURORI = 6'd35;
    localparam ALUREV8 = 6'd36;
    localparam ALUORCB  = 6'd37;
    localparam ALUSEXTH= 6'd38;
    localparam ALUSEXTB= 6'd39;
    localparam ALUCLZ  = 6'd40;
    localparam ALUCTZ  = 6'd41;
    localparam ALUCPOP = 6'd42;
