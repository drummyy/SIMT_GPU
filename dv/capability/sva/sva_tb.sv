// Capability probe: testbench for the SVA probe. Drives sva_dut's ports at
// the falling edge; assertions sample at the rising edge.
//
// Variants (+CAP_VARIANT=): pass, and one deliberate violation each:
//   ovl nov delay range unb fell stable past assume noact disable
// See probe.cfg for the exact expected failure counts per assertion.
module sva_tb;
  import cap_pkg::*;

  logic clk = 0, rst_n = 0;
  logic a = 0, b = 0, c = 0, req = 0, gnt = 0, start = 0, ack = 0;
  logic go = 0, busy = 0, fin = 0, hold = 0, inj = 0;
  logic [7:0] d = 0;
  logic [7:0] q;
  string v;

  sva_dut u_dut (.*);

  always #5 clk = ~clk;

  // Advance one cycle. Pulses are cleared; d increments unless hold was set
  // in the cycle just sampled (and the stable variant is not running).
  task automatic tick(int n = 1);
    repeat (n) begin
      @(posedge clk);
      @(negedge clk);
      if (!(hold && v != "stable")) d = d + 8'd1;
      {a, b, c, req, gnt, start, ack, go, fin, hold, inj} = '0;
    end
  endtask

  // req at t, gnt at t+dly (single-cycle pulses).
  task automatic req_gnt(int dly);
    req = 1;
    tick(dly);
    gnt = 1;
    tick(4);
  endtask

  initial begin
    v = variant();
    $display("CAP_INFO probe=sva variant=%s", v);
    @(negedge clk);
    tick(3);
    // Reset-time violation: a without b while rst_n = 0.
    if (v == "disable") begin
      a = 1;
      tick(2);
    end
    rst_n = 1;
    tick(2);

    // |-> and |=>, plus the assume (a && start) and the default-message check.
    a = 1;
    b = (v != "ovl");
    if (v == "assume") start = 1;
    tick();
    c = (v != "nov");
    if (v == "noact") b = 1;
    if (v == "assume") start = 1;  // keep start high: no extra $rose
    tick();
    if (v == "assume") begin
      ack = 1;
      tick(3);
    end else tick(3);

    // disable iff aborts an attempt in flight: a at t, reset at t+1, c = 0.
    if (v == "disable") begin
      a = 1;
      b = 1;
      tick();
      rst_n = 0;
      tick();
      rst_n = 1;
      tick(3);
    end

    // ##2: $rose(start) |-> ##2 ack.
    start = 1;
    tick(v == "delay" ? 3 : 2);
    ack = 1;
    tick(4);

    // ##[1:3] three times, delays 1, 2, 3 (delay 4 in the range variant).
    req_gnt(1);
    req_gnt(2);
    req_gnt(v == "range" ? 4 : 3);

    // go -> busy throughout ##[1:$] fin; $fell(busy) -> $past(fin).
    begin
      go   = 1;
      busy = 1;
      tick();
      if (v == "unb") busy = 0;
      tick();
      busy = 1;
      if (v == "fell") begin
        fin = 1;
        tick(2);
      end else begin
        tick();
        fin = 1;
        tick();
      end
      busy = 0;
      tick(3);
    end

    // hold |=> $stable(d).
    hold = 1;
    tick(3);

    // q == $past(d).
    inj = (v == "past");
    tick(3);

    done();
    $finish;
  end
endmodule
