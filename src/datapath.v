// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: CERN-OHL-S-2.0
// Source: https://github.com/omerbugraeminov/venomcpu

module datapath(
    input clk,
    input reset,
    input start,
    output [7:0] r1,
    input ubusy,
    output usend,
    output [7:0] udata,
    input [7:0] rxdata,
    input rxready,
    output rxclear
);  
    reg [31:0] csrdatar;
    reg ex2irq;
    wire intrrequest;
    reg laram;
    reg [31:0] latimerdata;
    reg [63:0] mtime, mtimegoal;
    reg mip;
    reg memmisal;
    reg ex2misalload;
    reg ex2misalstore;
    reg [5:0] ex2op;
    reg [9:0] ex2fastsel;
    reg ex2ispoly;
    reg [2:0] ex2f3;
    reg [4:0] ex2f5;
    reg ex2branch;
    reg ex2jal;
    reg ex2jalr;
    reg ex2pred;
    reg [15:0]ex2target;
    reg [1:0] ex2ctr;
    reg ex2csr;
    reg ex2valid;
    reg ex2ecall;
    reg ex2ebreak;
    reg ex2mret;
    reg ex2store;
    reg ex2load;
    reg ex2lr;
    reg ex2sc;
    reg ex2amo;
    reg ex2wen;
    reg [1:0] ex2wbsel;
    reg [4:0] ex2out;
    reg [31:0] ex2data;
    reg [31:0] ex2pc;
    reg [4:0] ex2opregA;
    reg [31:0] ex2A;
    reg [31:0] ex2B;
    reg [31:0] ex2fwdA;
    reg [31:0] ex2fwdB;
    reg [9:0] exfastsel;
    wire [31:0] jalrtarget;
    reg [15:0] idtarget;
    reg [15:0] extarget;
    reg exbranch;
    reg exjal;
    wire predtaken;
    wire [31:0] predtarget;
    wire [1:0] predctr;
    reg idpred;
    reg [1:0] idctr;
    reg expred;
    reg [1:0] exctr;
    reg redir;
    reg [31:0] redirpc;
    wire [31:0] rastop;//tahmin
    wire rasredir;
    wire flushnow = (mispred || ex2trap || ex2mret) && !amostall && !redir;
    wire flush = redir;
    always @(posedge clk) begin
        if(reset)
            redir <= 0;
        else
            redir <= flushnow;
        redirpc <= target;
    end
    wire actualtaken;
    wire mispred;
    reg [31:0] amoresult;
    reg [1:0] amoctn;
    reg [31:0] amoold;
    wire amostall;
    wire amo;
    reg examo;
    reg [4:0] exf5;
    reg memamo;
    assign amostall = memamo && (amoctn != 2'd3);
    reg [4:0] memf5;
    wire lr;
    wire sc;
    reg exlr;
    reg exsc;
    reg memlr;
    reg memsc;
    reg execall;
    reg exebreak;
    reg exmret;
    reg excsr;
    wire csr;
    reg exvalid;
    wire [31:0] lafinal;
    reg [1:0] laoff;    
    reg [2:0] laf3;
    reg laload;
    reg lauart;
    reg larx;
    reg [31:0] wbdata;
    reg [4:0] wbreg;
    reg wbenable;
    reg killid;
    wire [31:0] instid;
    reg [31:0] ladata;
    reg [4:0] lareg;
    reg laenable;
    reg [31:0] exA;
    reg [31:0] exB;
    reg [5:0] exop;
    reg exispoly;
    reg [31:0] exdata;
    reg [4:0] exout;
    reg exwen;
    reg exload;
    reg exstore;
    reg [2:0] exf3;
    reg istkn;
    wire [31:0] target;
    reg [4:0] exopregA;
    reg [4:0] exopregB;
    reg [31:0] memalu;
    reg [31:0] memdata;
    reg [31:0] memA;
    reg [4:0] memout;
    reg memwen;
    reg memstore;
    reg [1:0] memwbsel;
    wire [31:0] data;
    wire [31:0] pc;
    wire polystart = ex2ispoly&&!runi&&!flush;
    wire loadstall;
    wire stall = (runi ? !aludone : (ex2ispoly&&!flush)) || amostall;
    wire [31:0] muxresult;
    wire [31:0] mtvecout;
    wire [31:0] mepcout;
    wire ex2misal = ex2misalstore || ex2misalload;
    wire ex2trap = ex2ecall || ex2ebreak || ex2misal|| ex2irq;
    reg resvalid;
    reg [31:0] resaddr;
    wire scok = memsc && resvalid && (resaddr == memalu);
    reg [31:0] idpc;
    reg [31:0] if2pc;
    reg if2pred;
    reg [1:0] if2ctr;
    reg [15:0] if2target;
    reg killif2;
    reg [31:0] idinst;
    reg [31:0] expc;
    reg [31:0] mempc4;
    reg [2:0] memf3;
    assign usend = memstore && (memalu == 32'hFFF0);
    assign udata = memA[7:0];
    assign rxclear = laload && larx && laenable;
    pcounter pcmodule(
        .address(flush ? redirpc : rasredir ? rastop : predtarget),
        .pc(pc),
        .jump(flush || predtaken || rasredir),
        .reset(reset),
        .clk(clk),
        .stall(stall || (loadstall&&!flush))
    );
    bpu branchpredunit(
        .clk(clk),
        .reset(reset),
        .pc(pc),
        .predtaken(predtaken),
        .predtarget(predtarget),
        .predctr(predctr),
        .upd((ex2branch || ex2jal || ex2jalr) && !stall && !flush),
        .updpc(ex2pc),
        .updtaken(actualtaken),
        .updtarget(ex2jalr ? target : ex2pc + ex2data),
        .updctr(ex2ctr)
    );
    wire [31:0] outinsmem;
    wire [6:0] opcode;
    wire [4:0] opregA;
    wire [4:0] opregB;
    wire [4:0] outreg;
    wire [2:0] funct3;
    wire [6:0] funct7;
    wire [4:0] funct5;
    assign jalrtarget = (ex2data + ex2fwdA) & ~32'd1;
    assign funct5 = funct7[6:2];
    instructions inst(
        .inst(instid),
        .opcode(opcode),
        .rs1(opregA),
        .rs2(opregB),
        .rd(outreg),
        .imm(data),
        .funct3(funct3),
        .funct7(funct7)
    );
    reg [1:0] exwbsel;
    wire regwrite;
    wire alusrc;
    wire memread;
    wire memwrite;
    wire branch;
    wire jal;
    wire auipc;
    wire jalr;
    wire [1:0] wbsel;
    reg exauipc;
    reg exjalr;
    reg exalusrc;
    wire [5:0] aluop;
    wire ecall;
    wire ebreak;
    wire mret;
    controlunit cu(
        .opcode(opcode),
        .regwrite(regwrite),
        .alusrc(alusrc),
        .memread(memread),
        .memwrite(memwrite),
        .branch(branch),
        .jal(jal),
        .auipc(auipc),
        .jalr(jalr),
        .wbsel(wbsel),
        .funct3(funct3),
        .funct7(funct7),
        .aluop(aluop),
        .csr(csr),
        .mret(mret),
        .ebreak(ebreak),
        .ecall(ecall),
        .funct12(instid[31:20]),
        .lr(lr),
        .sc(sc),
        .amo(amo)
    );
    wire iscall;//çağrı varmı
    wire isret;//ret mi
    assign iscall = (jal || jalr) && (outreg == 5'd1 || outreg == 5'd5);
    assign isret = jalr && (opregA == 5'd1 || opregA == 5'd5) && !(outreg == 5'd1 || outreg == 5'd5);
    wire idmove;
    assign idmove = !stall && !loadstall && !flush;
    assign rasredir = isret && idmove && !(idpred && (idtarget == rastop[15:0])); //ras tekrar yönlendirme (directt);
    ras ras(
        .clk(clk),
        .reset(reset),
        .push(iscall && idmove),
        .pop(isret && idmove),
        .pred(rastop),
        .pushaddr(idpc + 4)
    );
    wire [31:0] reddataA;
    wire [31:0] reddataB;
    regfile regfile(
        .clock(clk),
        .wrtenable(wbenable),
        .wrtslct(wbreg),
        .wrtdata(wbdata),
        .reddataA(reddataA),
        .reddataB(reddataB),
        .redslctA(opregA),
        .redslctB(opregB),
        .r1out(r1)
    );
    wire [31:0] fwdA;
    wire [31:0] fwdB;
    wire [31:0] exfwdA;
    wire [31:0] exfwdB;
    assign fwdA = (wbenable && (wbreg == opregA)&& (wbreg != 0)) ? wbdata : reddataA;
    assign fwdB = (wbenable && (wbreg == opregB)&& (wbreg != 0)) ? wbdata : reddataB;
    reg fwdmemaluA;
    reg fwdmemdataA;
    reg fwdmempc4A;
    reg fwdlaA;
    reg fwdwbA;
    reg fwdmemaluB;
    reg fwdmemdataB;
    reg fwdmempc4B;
    reg fwdnoneA;
    reg fwdnoneB;
    reg fwdlaB;
    reg fwdwbB;
    wire pipemove;
    assign pipemove = !stall;
    wire [4:0] nextexregA;
    wire [4:0] nextexregB;
    assign nextexregA = pipemove ? opregA: exopregA;
    assign nextexregB = pipemove ? opregB: exopregB;
    wire nextmemwen;
    wire [4:0] nextmemreg;
    wire [1:0] nextmemwbsel;
    assign nextmemwbsel = pipemove ? ex2wbsel: memwbsel;
    assign nextmemwen = pipemove ? ex2wen: (amostall && memwen);
    assign nextmemreg = pipemove ? ex2out: memout;
    wire nextlawen;
    assign nextlawen = memwen && !amostall && (memwbsel != 2'b01);
    wire memhitA;
    wire memhitB;
    wire lahitA;
    wire lahitB;
    wire wbhitA;
    wire wbhitB;
    assign memhitA = nextmemwen && (nextmemreg == nextexregA) && (nextexregA != 0);
    assign memhitB = nextmemwen && (nextmemreg == nextexregB) && (nextexregB != 0);
    assign lahitA = nextlawen && (memout == nextexregA) && (nextexregA != 0);
    assign lahitB = nextlawen && (memout == nextexregB) && (nextexregB != 0);
    assign wbhitA = laenable && (lareg == nextexregA) && (nextexregA != 0);
    assign wbhitB = laenable && (lareg == nextexregB) && (nextexregB != 0);
    always @(posedge clk) begin
        if (reset) begin
            fwdmemaluA <= 0;
            fwdmemaluB <= 0;
            fwdmemdataA <= 0;
            fwdmemdataB<= 0;
            fwdmempc4A <= 0;
            fwdmempc4B <= 0;
            fwdlaA <= 0;
            fwdwbA <= 0;
            fwdlaB <= 0;
            fwdwbB <= 0;
            fwdnoneA <= 1;
            fwdnoneB <= 1;
        end
        else begin
            fwdmemaluA <= memhitA && !nextmemwbsel[1];
            fwdmemdataA <= memhitA && (nextmemwbsel == 2'b10);
            fwdmempc4A <= memhitA && (nextmemwbsel == 2'b11);
            fwdlaA <= lahitA && !memhitA;
            fwdwbA <= wbhitA && !memhitA && !lahitA;
            fwdnoneA <= !memhitA && !lahitA && !wbhitA;
            fwdmemaluB <= memhitB && !nextmemwbsel[1];
            fwdmemdataB <= memhitB && (nextmemwbsel == 2'b10);
            fwdmempc4B <= memhitB && (nextmemwbsel == 2'b11);
            fwdlaB <= lahitB && !memhitB;
            fwdwbB <= wbhitB && !memhitB && !lahitB;
            fwdnoneB <= !memhitB && !lahitB && !wbhitB;
        end
    end
    assign exfwdA = ({32{fwdmemaluA}}&memalu) |
                    ({32{fwdmemdataA}}&memdata) |
                    ({32{fwdmempc4A}}&mempc4) |
                    ({32{fwdlaA}}&ladata) |
                    ({32{fwdwbA}}&wbdata) |
                    ({32{fwdnoneA}}&exA);
    assign exfwdB = ({32{fwdmemaluB}}&memalu) |
                    ({32{fwdmemdataB}}&memdata) |
                    ({32{fwdmempc4B}}&mempc4) |
                    ({32{fwdlaB}}&ladata) |
                    ({32{fwdwbB}}&wbdata) |
                    ({32{fwdnoneB}}&exB);
    assign loadstall = preloadstall;
    wire [1:0] exaddrlow;
    wire exmisalres;
    assign exaddrlow = exfwdA[1:0] + exdata[1:0];
    assign exmisalres = ((exf3[1:0] == 2'b10) && (exaddrlow != 2'b00)) ||
                        ((exf3[1:0] == 2'b01) && exaddrlow[0]);
    wire [4:0] nextrsA;
    wire [4:0] nextrsB;
    assign nextrsA = outinsmem[19:15];
    assign nextrsB = outinsmem[24:20];
    wire nextexhit = regwrite && (outreg != 0) &&
                      ((outreg == nextrsA) || (outreg == nextrsB));
    wire nextmemhit = ((exwbsel == 2'b01) || exsc) && exwen && (exout != 0) &&
                      ((exout == nextrsA) || (exout == nextrsB));
    wire nextex2hit = ((ex2wbsel == 2'b01) || ex2sc) && ex2wen && (ex2out != 0) &&
                      ((ex2out == nextrsA) || (ex2out == nextrsB));
    wire ex2loadhit = ((ex2wbsel == 2'b01) || ex2sc) && ex2wen && (ex2out != 0) &&
                      ((ex2out == opregA) || (ex2out == opregB));
    reg preloadstall;
    always @(posedge clk) begin
        if(reset || flush)
            preloadstall <= 0;
                else if(stall)
            preloadstall <= (exwen && (exout != 0) && ((exout == opregA) || (exout == opregB))) || ex2loadhit ||
                            (amostall && ((memwbsel == 2'b01) || memsc) && memwen && (memout != 0) && ((memout == opregA) || (memout == opregB)));
        else if(loadstall)
            preloadstall <= (((exwbsel == 2'b01) || exsc) && exwen && (exout != 0) && ((exout == opregA) || (exout == opregB))) || ex2loadhit;
        else
            preloadstall <= !killif2 && (nextexhit || nextmemhit || nextex2hit);
    end
    wire [31:0] aluresult;
    wire aludone;
    wire ispoly;
    wire [31:0] aluA;
    assign aluA = exauipc ? expc: exfwdA;
    wire [31:0] aluimmb;
    assign aluimmb = exalusrc ? exdata: exfwdB;
    alu alu(
        .clk(clk),
        .reset(reset),
        .start(polystart),
        .a(ex2A),
        .b(ex2B),
        .op(ex2op),
        .result(aluresult),
        .done(aludone),
        .ispoly(ispoly),
        .poly(ex2ispoly),
        .fastsel(ex2fastsel)
    );
    wire [31:0] loaddata;
    assign lafinal = laram ? loaddata : laload ? (lauart ? {30'd0, rxready, ubusy} : larx ? {24'd0, rxdata} : latimerdata) : ladata;
    lsu lsu(
        .clk(clk),
        .address(memalu),
        .wrtenable((memstore && (!memsc || scok)) || (memamo && amoctn == 2'd3)),
        .wrtdata(memamo ? amoresult : memA),
        .funct3(memf3),
        .loaddata(loaddata),
        .addressB(pc),
        .reddataB(outinsmem),
        .enB(!(stall || loadstall)),
        .rdoff(laoff),
        .ldtype(laf3)
    );
    mux mux(
    .a(memalu),
    .b(loaddata),
    .c(memdata),
    .select(memwbsel),
    .muxrslt(muxresult),
    .d(mempc4)
    );
    always @(posedge clk) begin
        case(memf5)
            5'b00000: amoresult <= amoold + memA;
            5'b00001: amoresult <= memA;
            5'b00100: amoresult <= amoold^memA;
            5'b01100: amoresult <= amoold&memA;
            5'b01000: amoresult <= amoold|memA;
            5'b10000: amoresult <= ($signed(amoold) < $signed (memA)) ? amoold: memA;
            5'b10100: amoresult <= ($signed(amoold) < $signed(memA)) ? memA : amoold;
            5'b11000: amoresult <= (amoold < memA) ? amoold : memA;
            5'b11100: amoresult <= (amoold < memA) ? memA : amoold;
            default:  amoresult <= memA;
        endcase
    end
    always @(posedge clk) begin
        if (reset)
            resvalid <= 0;
        else if (memlr) begin
            resvalid <= 1;
            resaddr <= memalu;
        end
        else if (memsc)
            resvalid <= 0;
    end
    always @(posedge clk) begin
        if(reset) 
            amoctn <= 0;
        else if(amostall)
            amoctn <= amoctn + 1;
        else
            amoctn <= 0;
            amoold <= loaddata;
    end
    reg runi;
    always @(posedge clk) begin
        if (reset)
            runi <= 1'b0;
        else if (!runi) begin
                if(ex2ispoly)
                    runi <= 1'b1;
        end
        else begin
            if(aludone)
                runi <= 1'b0;
            end
    end
    localparam NOP = 32'h00000013;
    assign instid = killid ? NOP:idinst;
    always @(posedge clk) begin
        if (reset) begin
            killid <= 1;
            idpc <= 0;
            idpred <= 0;
            idctr <= 0;
            idtarget <= 0;
            idinst <= 0;
            
        end
        else if (flush) begin
            killid <= 1;
            idpc <= 0;
            idpred <= 0;
        end
        else if (stall || loadstall) begin
            killid <= killid;
            idpc <= idpc;
            idpred <= idpred;
            idctr <= idctr; 
        end
        else if (rasredir) begin
            killid <= 1;
            idpred <= 0;
        end
        else begin
            killid <= killif2;
            idpc <= if2pc;
            idpred <= if2pred;
            idctr <= if2ctr;
            idtarget <= if2target;
            idinst <= outinsmem;
        end

    end
    always @(posedge clk) begin
        if(reset) begin
            killif2 <= 1;
            if2pc <= 0;
            if2pred <= 0;
            if2ctr <= 0;
            if2target <= 0;
        end
        else if(flush) begin
            killif2 <= 1;
            if2pred <= 0;
        end
        else if(stall || loadstall) begin end
        else if(rasredir) begin
            killif2 <= 1;
            if2pred <= 0;
        end
        else begin
            killif2 <= 0;
            if2pc <= pc;
            if2pred <= predtaken;
            if2ctr <= predctr;
            if2target <= predtarget[15:0];
        end
    end
    always @(posedge clk) begin
        ladata <= memsc ? {31'd0, !scok} : muxresult;
        lareg <= memout;
        laoff <= memalu[1:0];
        laf3 <= memf3;
        laload <= (memwbsel == 2'b01);
        lauart <= (memalu == 32'hFFF0);
        larx <= (memalu == 32'hFFF4);
        laram <= (memwbsel == 2'b01) && (memalu != 32'hFFF0) && (memalu != 32'hFFF4) && (memalu[31:4] != 28'hFFE);
        case(memalu[3:2])
            2'd0: latimerdata <= mtime[31:0];
            2'd1: latimerdata <= mtime[63:32];
            2'd2: latimerdata <= mtimegoal[31:0];
            2'd3: latimerdata <= mtimegoal[63:32];
        endcase
        if (reset)
            laenable <= 0;
        else 
            laenable <= memwen && !amostall;
    end
    always @(posedge clk) begin
        if (reset) begin
            exA <= 0;
            exB <= 0;
            exop <= 0;
            exdata <= 32'b0;
            exout <= 0;
            exwen <= 0;
            exload <= 0;
            exlr <= 0;
            exsc <= 0;
            exstore <= 0;
            exopregA <= 0;
            exopregB <= 0;
            exwbsel <= 0;
            exalusrc <= 0;
            exbranch <= 0;
            exjal <=0;
            exauipc <= 0;
            exjalr <=0;
            expc <= 0;
            exf3 <= 0;
            excsr <= 0;
            exvalid <= 0;
            execall <= 0;
            exebreak <= 0;
            exmret <= 0;
            examo <= 0;
            exf5 <= 0;
            expred <= 0;
            exispoly <= 0;
            extarget <= 0;
        end
        else if (flush) begin
            exwen <= 0;
            exstore <= 0;
            exbranch <= 0;
            exjal <= 0;
            exauipc <= 0;
            exjalr <= 0;
            exload <= 0;
            exlr <= 0;
            exsc <= 0;
            exf3 <= 0;
            excsr <= 0;
            exvalid <= 0;
            exmret <= 0;
            exebreak <= 0;
            execall <=0;
            examo <= 0;
            exf5 <= 0;
            expred <= 0;
            exop <= 0;
            exispoly <= 0;

        end
        else if (loadstall && !stall) begin
            exwen <= 0;
            exload <= 0;
            exlr <= 0;
            exsc <= 0;
            exstore <= 0;
            exbranch <= 0;
            exjal <= 0;
            exauipc <= 0;
            exjalr <= 0;
            excsr <= 0;
            exvalid <= 0;
            exmret <= 0;
            exebreak <= 0;
            execall <=0;
            examo <= 0;
            exf5 <= 0;
            expred <= 0;
            exispoly <= 0;
        end     
        else if (!stall) begin
            exA <= fwdA;
            exB <= fwdB;
            exop <= aluop;
            exfastsel <= (!csr && aluop < 10) ? (10'd1 << aluop) : 10'd0;
            exdata <= data;
            exout <= outreg;
            exwen <= regwrite;
            exload <= memread;
            exlr <= lr;
            exsc <= sc;
            exstore <= memwrite;
            exwbsel <= wbsel;
            exbranch <= branch;
            exjal <= jal;
            exauipc <= auipc;
            exjalr <= jalr;
            exalusrc <= alusrc;
            exopregA <= opregA;
            exopregB <= opregB;
            expc <= idpc;
            exf3 <= funct3;
            excsr <= csr;
            exvalid <= !killid;
            execall <= ecall;
            exebreak <= ebreak;
            exmret <= mret;
            exf5 <= funct5;
            examo <= amo;
            expred <= isret ? 1'b1 : idpred;
            extarget <= isret ? rastop[15:0] : idtarget;
            exctr <= idctr;
            exispoly <= (aluop >= 6'd10 && aluop <= 6'd17 || aluop >= 6'd18 || csr);
        end
        else begin
            exA <= exfwdA;
            exB <= exfwdB;
        end
end
    wire [31:0] csrdata;
    always @(posedge clk) begin
        if (reset) begin
            memwen <= 0;
            memstore <= 0;
            memlr <= 0;
            memsc <= 0;
            mempc4 <= 0;
            memf3 <= 0;
            memamo <= 0;
            memf5 <= 0;
            memmisal <= 0;
        end else if (!amostall) begin
            memalu <= ({32{ex2csr}} & csrdatar) | aluresult;
            memdata <= ex2data;
            memA <= ex2fwdB;
            memout <= ex2out;
            memwen   <= ex2wen   && !stall && !flush && !ex2misal && !ex2irq;
            memstore <= ex2store && !stall && !flush && !ex2misal && !ex2irq;
            memlr    <= ex2lr    && !stall && !flush && !ex2misal && !ex2irq;
            memsc    <= ex2sc    && !stall && !flush && !ex2misal && !ex2irq;
            memamo   <= ex2amo   && !stall && !flush && !ex2misal && !ex2irq;
            memwbsel <= ex2wbsel;
            mempc4 <= ex2pc + 4;
            memf3 <= ex2f3;
            memf5 <= ex2f5;
            memmisal <= ex2misal && !stall && !flush && !ex2irq;
        end
    end
    localparam BEQ = 3'b000;
    localparam BNE = 3'b001;
    localparam BLT = 3'b100;
    localparam BGE = 3'b101;
    localparam BLTU = 3'b110;
    localparam BGEU = 3'b111;
    always @(*) begin
        if(ex2f3 == BEQ) begin
            if(ex2fwdA == ex2fwdB)
                istkn = 1;
            else
                istkn = 0;
            end
        else if (ex2f3 == BNE) begin
            if(ex2fwdA != ex2fwdB)
                istkn = 1;
            else 
                istkn = 0;
            end
        else if (ex2f3 == BLT) begin
            if($signed(ex2fwdA) < $signed(ex2fwdB))
                istkn = 1;
            else 
                istkn = 0;
            end
        else if (ex2f3 == BGE) begin
            if($signed(ex2fwdA) >= $signed(ex2fwdB))
                istkn = 1;
            else 
                istkn = 0;
            end
        else if(ex2f3 == BLTU) begin
            if(ex2fwdA < ex2fwdB) 
                istkn = 1;
            else
                istkn = 0;
            end
        else if (ex2f3 == BGEU) begin
            if(ex2fwdA >= ex2fwdB)
                istkn = 1;
            else 
                istkn = 0;
            end
        else
            istkn = 0;
        end
    assign actualtaken = (ex2branch && istkn) || ex2jal || ex2jalr;
    assign mispred = (actualtaken != ex2pred)||(ex2jalr && jalrtarget != {16'd0,ex2target});
    assign target = ex2trap ? mtvecout :
                    ex2mret ? mepcout :
                    ex2jalr ? jalrtarget : ex2pred ? ex2pc + 4 : ex2pc + ex2data;
    always @(posedge clk) begin
        if(reset)
            wbenable <= 0;
        else begin
            wbenable <= laenable;
            wbdata <= lafinal;
            wbreg <= lareg;
        end
    end
    csr csrunit(
        .clk(clk),
        .reset(reset),
        .en(ex2csr && !stall &&!flush),
        .addr(ex2data[11:0]),
        .f3(ex2f3),
        .rs1val(ex2fwdA),
        .uimm(ex2opregA),
        .retire(ex2valid && !stall && !flush && !ex2irq),
        .rdata(csrdata),
        .trap(ex2trap && !stall && !flush),
        .trappc(ex2pc),
        .cause(ex2irq ? 32'h80000007 : ex2ecall ? 32'd11 : ex2misalload ? 32'd4 : ex2misalstore ? 32'd6 : 32'd3),
        .mtvecout(mtvecout),
        .mepcout(mepcout),
        .mtvaladdr(memalu),
        .memmisal(memmisal),
        .mret(ex2mret && !stall && !flush),
        .mip(mip),
        .intrrequest(intrrequest)
    );
    always @(posedge clk) csrdatar <= csrdata;
    always @(posedge clk) begin
        if(reset) begin
            mtimegoal <= 64'hFFFFFFFFFFFFFFFF;
            mip <= 0;
            mtime <= 0;
        end
        else begin
            mtime <= mtime + 1;
            mip <= (mtime >= mtimegoal);
            if(memsc == 0 && memstore == 1 && memalu == 32'hFFE8)
                mtimegoal[31:0] <= memA;
            if(memsc == 0 && memstore == 1 && memalu == 32'hFFEC)
                mtimegoal[63:32] <= memA;
        end
    end
    always @(posedge clk) begin
        if(reset || flush) begin
            ex2wen <= 0;
            ex2store <= 0;
            ex2load <= 0;
            ex2lr <= 0;
            ex2sc <= 0;
            ex2amo <= 0;
            ex2branch <= 0;
            ex2jal <= 0;
            ex2jalr <= 0;
            ex2csr <= 0;
            ex2valid <= 0;
            ex2ecall <= 0;
            ex2mret <= 0;
            ex2ebreak <= 0;
            ex2ispoly <= 0;
            ex2pred <= 0;
            ex2misalload <= 0;
            ex2misalstore <= 0;
            ex2irq <= 0;
        end
        else if(stall) begin end
        else begin
            ex2A <= aluA;
            ex2B <= aluimmb;
            ex2fwdA <= exfwdA;
            ex2fwdB <= exfwdB;
            ex2op <= exop;
            ex2fastsel <= exfastsel;
            ex2ispoly <= exispoly;
            ex2f3 <= exf3;
            ex2f5 <= exf5;
            ex2branch <= exbranch;
            ex2jal <= exjal;
            ex2jalr <= exjalr;
            ex2pred <= expred;
            ex2target <= extarget;
            ex2ctr <= exctr;
            ex2csr <= excsr;
            ex2valid <= exvalid;
            ex2ecall <= execall;
            ex2ebreak <= exebreak;
            ex2mret <= exmret;
            ex2store <= exstore;
            ex2load <= exload;
            ex2lr <= exlr;
            ex2sc <= exsc;
            ex2amo <= examo;
            ex2wen <= exwen;
            ex2wbsel <= exwbsel;
            ex2out <= exout;
            ex2data <= exdata;
            ex2pc <= expc;
            ex2opregA <= exopregA;
            ex2misalload <= exmisalres && (exload || exlr) && !examo;
            ex2misalstore <= exmisalres && (exstore || exsc || examo);
            ex2irq <= (exvalid && intrrequest && !exispoly && !ex2csr);
        end
    end
endmodule





