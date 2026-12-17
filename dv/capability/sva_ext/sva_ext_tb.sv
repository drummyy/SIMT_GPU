// Capability probe: stub DUT and testbench for sva_ext. The stub has only
// input ports; sva_ext_sva.sv is bound to them.
//
// Variants (+CAP_VARIANT=): pass, or the name of one assertion (x_rep, ...)
// whose scenario is changed into exactly one violation.
module sva_ext_dut (
    input logic        clk,
    input logic [17:0] en,
    input logic        a,
    input logic        b,
    input logic        c,
    input logic        req,
    input logic        gnt,
    input logic        fin,
    input logic        go,
    input logic        we,
    input logic [ 3:0] oh,
    input logic [ 3:0] cfg,
    input logic [ 7:0] din,
    input logic [ 7:0] dout
);
endmodule

module sva_ext_tb;
  import cap_pkg::*;

  logic clk = 0;
  logic [17:0] en = '0;
  logic a = 0, b = 0, c = 0, req = 0, gnt = 0, fin = 0, go = 0, we = 0;
  logic [3:0] oh = 0, cfg = 0;
  logic [7:0] din = 0, dout = 0;
  string v;

  sva_ext_dut u_dut (.*);

  always #5 clk = ~clk;

  // One cycle: values set before the call are sampled at the next rising
  // edge; afterwards every pulse is cleared. en stays as set.
  task automatic tick(int n = 1);
    repeat (n) begin
      @(posedge clk);
      @(negedge clk);
      {a, b, c, req, gnt, fin, go, we} = '0;
      oh = 0;
      dout = 0;
    end
  endtask

  // Run scenario k: enable en[k], run body, idle, disable.
  function automatic bit bad(string name);
    return v == name;
  endfunction

  initial begin
    v = variant();
    $display("CAP_INFO probe=sva_ext variant=%s", v);
    @(negedge clk);
    tick(2);

    // x_rep: a |-> b[*2] ##1 c
    en[0] = 1;
    a = 1;
    b = 1;
    tick();
    b = !bad("x_rep");
    tick();
    c = 1;
    tick(4);
    en[0] = 0;

    // x_rep_0inf: a |-> b ##1 b[*0:$] ##1 c
    en[1] = 1;
    a = 1;
    b = 1;
    tick();
    b = !bad("x_rep_0inf");
    tick();
    c = 1;
    tick(4);
    en[1] = 0;

    // x_goto: req |-> gnt[->2] ##1 fin
    en[2] = 1;
    req   = 1;
    tick();
    gnt = 1;
    tick(2);
    gnt = 1;
    tick();
    fin = !bad("x_goto");
    tick(4);
    en[2] = 0;

    // x_nonc: req |-> gnt[=2] ##1 fin (a third gnt before fin breaks it)
    en[3] = 1;
    req   = 1;
    tick();
    gnt = 1;
    tick();
    gnt = 1;
    tick();
    gnt = bad("x_nonc");
    tick();
    fin = 1;
    tick(4);
    en[3] = 0;

    // x_onehot0
    en[4] = 1;
    oh = bad("x_onehot0") ? 4'b0110 : 4'b0100;
    tick();
    en[4] = 0;
    tick(2);

    // x_unknown
    en[5] = 1;
    din   = bad("x_unknown") ? 8'hxx : 8'h5a;
    tick();
    en[5] = 0;
    din   = 0;
    tick(2);

    // x_changed: cfg changes only with we
    en[6] = 1;
    tick(2);
    cfg = 4'h3;
    we  = !bad("x_changed");
    tick(2);
    en[6] = 0;
    tick(2);

    // x_countones: exactly two ones
    en[7] = 1;
    oh = bad("x_countones") ? 4'b0111 : 4'b0011;
    tick();
    en[7] = 0;
    tick(2);

    // x_lv: data captured at go must come out +1 two cycles later
    en[8] = 1;
    go = 1;
    din = 8'd5;
    tick();
    din = 8'd9;  // changes after capture; the local variable must keep 5
    tick();
    dout = bad("x_lv") ? 8'd7 : 8'd6;
    tick(4);
    en[8] = 0;
    din = 0;

    // x_first: a |-> first_match(##[1:3] b) ##1 c
    en[9] = 1;
    a = 1;
    tick(2);
    b = 1;
    tick();
    c = !bad("x_first");
    tick(5);
    en[9] = 0;

    // x_within: b[->1] within (c ##3 1)
    en[10] = 1;
    a = 1;
    c = 1;
    tick(2);
    b = !bad("x_within");
    tick(5);
    en[10] = 0;

    // x_intersect: (b ##[1:4] c) intersect (##3 1): c exactly at +3
    en[11] = 1;
    a = 1;
    b = 1;
    if (bad("x_intersect")) begin
      tick(2);
      c = 1;
      tick(5);
    end else begin
      tick(3);
      c = 1;
      tick(4);
    end
    en[11] = 0;

    // x_until_alt: a |=> (b && !c)[*0:$] ##1 c
    en[12] = 1;
    a = 1;
    tick();
    b = 1;
    tick();
    b = !bad("x_until_alt");
    tick();
    c = 1;
    tick(4);
    en[12] = 0;

    // x_and: (##1 b) and (##2 c)
    en[13] = 1;
    a = 1;
    tick();
    b = 1;
    tick();
    c = !bad("x_and");
    tick(4);
    en[13] = 0;

    // x_or: (##1 b) or (##2 c): only c in the pass case, neither in bad
    en[14] = 1;
    a = 1;
    tick(2);
    c = !bad("x_or");
    tick(4);
    en[14] = 0;

    // x_ifelse: if (b) ##1 c else ##1 !c
    en[15] = 1;
    a = 1;
    b = 1;
    tick();
    c = 1;
    tick(3);
    a = 1;
    b = 0;
    tick();
    c = bad("x_ifelse");
    tick(4);
    en[15] = 0;

    // x_dly_unb: a |-> b throughout (##[2:$] c); b drops after c (pass)
    // or before it (bad)
    en[16] = 1;
    a = 1;
    b = 1;
    tick();
    b = !bad("x_dly_unb");
    tick();
    b = 1;
    c = 1;
    tick(4);
    en[16] = 0;

    // x_with: a |=> b throughout c[->1]: b also needed in the c cycle
    en[17] = 1;
    a = 1;
    tick();
    b = 1;
    tick();
    b = !bad("x_with");
    c = 1;
    tick(4);
    en[17] = 0;

    tick(2);
    done();
    $finish;
  end
endmodule
