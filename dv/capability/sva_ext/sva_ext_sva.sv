// Capability probe: further SVA operators a block checker is likely to need,
// in a bind file with default clocking. Each assertion is gated by its own
// en[k] bit, so the testbench can exercise (and break) one at a time.
// IEEE 1800-2017 clause 16.
module sva_ext_sva (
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
  localparam int N = 18;
  int nf[N];
  string names[N] = '{
      "x_rep",
      "x_rep_0inf",
      "x_goto",
      "x_nonc",
      "x_onehot0",
      "x_unknown",
      "x_changed",
      "x_countones",
      "x_lv",
      "x_first",
      "x_within",
      "x_intersect",
      "x_until_alt",
      "x_and",
      "x_or",
      "x_ifelse",
      "x_dly_unb",
      "x_with"
  };

  default clocking cb @(posedge clk);
  endclocking

  function automatic void fail(int k);
    nf[k]++;
    $error("SVA_FAIL %s", names[k]);
  endfunction

  // Local variable carries data from go to the check two cycles later.
  property p_lv;
    logic [7:0] x;
    (en[8] && go,
    x = din
    ) |-> ##2 (dout == x + 8'd1);
  endproperty

  x_rep :
  assert property (en[0] && a |-> b [* 2] ##1 c)
  else fail(0);
  // b [*1:$] is broken in xsim (sva_gaps); this is the equivalent form.
  x_rep_0inf :
  assert property (en[1] && a |-> b ##1 b [* 0: $] ##1 c)
  else fail(1);
  x_goto :
  assert property (en[2] && req |-> gnt [-> 2] ##1 fin)
  else fail(2);
  x_nonc :
  assert property (en[3] && req |-> gnt [= 2] ##1 fin)
  else fail(3);
  x_onehot0 :
  assert property (en[4] |-> $onehot0(oh))
  else fail(4);
  x_unknown :
  assert property (en[5] |-> !$isunknown(din))
  else fail(5);
  x_changed :
  assert property (en[6] && $changed(cfg) |-> we)
  else fail(6);
  x_countones :
  assert property (en[7] |-> $countones(oh) == 2)
  else fail(7);
  x_lv :
  assert property (p_lv)
  else fail(8);
  // Named so Verible can parse "first_match(...) ##1 c" (identical meaning).
  sequence s_first_b; first_match (##[1:3] b); endsequence
  x_first :
  assert property (en[9] && a |-> s_first_b ##1 c)
  else fail(9);
  x_within :
  assert property (en[10] && a |-> b [-> 1] within (c ##3 1'b1))
  else fail(10);
  x_intersect :
  assert property (en[11] && a |-> (b ##[1:4] c) intersect (##3 1'b1))
  else fail(11);
  // until is broken in xsim (sva_gaps); weak "b until c" written as a
  // sequence: b (and no c) for zero or more cycles, then c.
  x_until_alt :
  assert property (en[12] && a |=> (b && !c) [* 0: $] ##1 c)
  else fail(12);
  x_and :
  assert property (en[13] && a |-> (##1 b) and(##2 c))
  else fail(13);
  x_or :
  assert property (en[14] && a |-> (##1 b) or(##2 c))
  else fail(14);
  x_ifelse :
  assert property (en[15] && a |-> if (b) ##1 c else ##1 !c)
  else fail(15);
  // ##[m:$] with several open threads: c at t+2 ends the obligation even
  // though b drops at t+3.
  x_dly_unb :
  assert property (en[16] && a |-> b throughout (##[2:$] c))
  else fail(16);
  // until_with written as throughout + goto: b must hold up to and
  // including the first c.
  x_with :
  assert property (en[17] && a |=> b throughout c [-> 1])
  else fail(17);

  final begin
    for (int k = 0; k < N; k++) $display("CAP_COUNT %s %0d", names[k], nf[k]);
  end
endmodule

bind sva_ext_dut sva_ext_sva u_sva (.*);
