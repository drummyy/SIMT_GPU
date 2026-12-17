// Capability probe: SVA constructs that xsim 2025.2 accepts but evaluates
// wrongly or ignores. Each check is gated by its own en[k] bit. The
// testbench drives, per check, a trace that IEEE 1800-2017 says must pass
// (variant pass) or must fail exactly once (variant <check name>). probe.cfg
// records the LRM count and the count xsim actually produces; these
// constructs are banned from DV code (RESULTS.md).
module sva_gaps_chk (
    input logic       clk,
    input logic [9:0] en,
    input logic       a,
    input logic       b,
    input logic       c,
    input logic       go,
    input logic       fin
);
  localparam int N = 10;
  int nf[N];
  string names[N] = '{
      "g_rep1",
      "g_until",
      "g_nexttime",
      "g_always",
      "g_strong",
      "g_s_eventually",
      "g_accept_on",
      "g_sync_reject_on",
      "g_cover",
      "g_eventually"
  };

  default clocking cb @(posedge clk);
  endclocking

  function automatic void fail(int k);
    nf[k]++;
    $error("SVA_FAIL %s", names[k]);
  endfunction

  g_rep1 :
  assert property (en[0] && a |=> b [* 1: $] ##1 c)
  else fail(0);
  g_until :
  assert property (en[1] && a |=> b until c)
  else fail(1);
  g_nexttime :
  assert property (en[2] && a |-> nexttime b)
  else fail(2);
  g_always :
  assert property (en[3] && a |-> always[1: 2] b)
  else fail(3);
  g_strong :
  assert property (en[4] && go |-> strong (##[1:$] fin))
  else fail(4);
  g_s_eventually :
  assert property (en[5] && go |-> s_eventually fin)
  else fail(5);
  g_accept_on :
  assert property (accept_on (fin) (en[6] && a |=> b))
  else fail(6);
  g_sync_reject_on :
  assert property (sync_reject_on (fin) (en[7] && a |=> b))
  else fail(7);
  // A cover's pass action counts matches; here the count is printed as the
  // number of "failures" so it uses the same CAP_COUNT reporting.
  g_cover :
  cover property (en[8] && a ##1 b) nf[8]++;
  g_eventually :
  assert property (en[9] && go |-> eventually[1: 3] fin)
  else fail(9);

  final begin
    for (int k = 0; k < N; k++) $display("CAP_COUNT %s %0d", names[k], nf[k]);
  end
endmodule

module sva_gaps_dut (
    input logic       clk,
    input logic [9:0] en,
    input logic       a,
    input logic       b,
    input logic       c,
    input logic       go,
    input logic       fin
);
endmodule

bind sva_gaps_dut sva_gaps_chk u_chk (.*);

module sva_gaps_tb;
  import cap_pkg::*;

  logic clk = 0;
  logic [9:0] en = '0;
  logic a = 0, b = 0, c = 0, go = 0, fin = 0;
  string v;

  sva_gaps_dut u_dut (.*);

  always #5 clk = ~clk;

  task automatic tick(int n = 1);
    repeat (n) begin
      @(posedge clk);
      @(negedge clk);
      {a, b, c, go, fin} = '0;
    end
  endtask

  function automatic bit bad(string name);
    return v == name;
  endfunction

  // t: a; t+1: b; t+2: b (pass) or nothing (bad); t+3: c
  task automatic until_trace(int k, string name);
    en[k] = 1;
    a = 1;
    tick();
    b = 1;
    tick();
    b = !bad(name);
    tick();
    c = 1;
    tick(4);
    en[k] = 0;
  endtask

  initial begin
    v = variant();
    $display("CAP_INFO probe=sva_gaps variant=%s", v);
    @(negedge clk);
    tick(2);

    until_trace(0, "g_rep1");
    until_trace(1, "g_until");

    // nexttime: t: a (b = 0); t+1: b
    en[2] = 1;
    a = 1;
    tick();
    b = !bad("g_nexttime");
    tick(4);
    en[2] = 0;

    // always [1:2]: t: a; t+1: b; t+2: b; t+3: b = 0
    en[3] = 1;
    a = 1;
    tick();
    b = 1;
    tick();
    b = !bad("g_always");
    tick(4);
    en[3] = 0;

    // accept_on(fin): t: a; t+1: b (pass) or nothing (bad)
    en[6] = 1;
    a = 1;
    tick();
    b = !bad("g_accept_on");
    tick(4);
    en[6] = 0;

    // sync_reject_on(fin): t: a; t+1: b, and fin in the bad variant
    en[7] = 1;
    a = 1;
    tick();
    b   = 1;
    fin = bad("g_sync_reject_on");
    tick(4);
    en[7] = 0;

    // cover (a ##1 b): two matches (pass) or one (bad variant g_cover)
    en[8] = 1;
    a = 1;
    tick();
    b = 1;
    tick(2);
    a = 1;
    tick();
    b = !bad("g_cover");
    tick(3);
    en[8] = 0;

    // eventually [1:3] fin: fin at t+2 (pass) or never (bad)
    en[9] = 1;
    go = 1;
    tick(2);
    fin = !bad("g_eventually");
    tick(5);
    en[9] = 0;

    // strong / s_eventually: fin at t+3 (pass) or never: the bad variant
    // ends the simulation with the obligation open.
    en[4] = 1;
    en[5] = 1;
    go = 1;
    tick(3);
    fin = !bad("g_strong");
    tick(4);

    done();
    $finish;
  end
endmodule
