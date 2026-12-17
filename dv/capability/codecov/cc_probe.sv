// Capability probe: code coverage (statement, branch, condition, toggle)
// collected with xelab -cc_type sbct and reported by xcrg.
//
// Variants (+CAP_VARIANT=):
//   full       every statement and branch of cc_dut runs, both terms of
//              a && b are seen true and false, cnt counts 0..3..0
//   hole       sel == 1 never driven: one statement, one branch missed
//   cond_hole  b is never 0 while sel == 2: the b term of a && b is
//              never false
//   tog_hole   cnt only counts to 2: cnt[1] never falls
//   line_gran  sel == 3 never driven: the one-line "if (...) cnt <= ..."
//              never runs its assignment, cnt never toggles
module cc_dut (
    input  logic       clk,
    input  logic [1:0] sel,
    input  logic       a,
    input  logic       b,
    output logic [3:0] y
);
  logic [1:0] cnt = '0;  // internal state, for toggle coverage

  always_ff @(posedge clk) begin
    if (sel == 2'd0) begin
      y <= 4'd1;
    end else if (sel == 2'd1) begin
      y <= 4'd2;
    end else if (a && b) begin
      y <= 4'd4;
    end else begin
      y <= 4'd8;
    end
    // Deliberately on one line: statement coverage is counted per line.
    if (sel == 2'd3) cnt <= cnt + 2'd1;
  end
endmodule

module cc_probe;
  import cap_pkg::*;

  logic clk = 0;
  logic [1:0] sel = 0;
  logic a = 0, b = 0;
  logic [3:0] y;

  cc_dut u_dut (.*);

  always #5 clk = ~clk;

  task automatic apply(logic [1:0] s, logic aa, logic bb);
    @(negedge clk);
    sel = s;
    a   = aa;
    b   = bb;
  endtask

  initial begin
    string v;
    v = variant();
    $display("CAP_INFO probe=codecov variant=%s", v);
    apply(0, 0, 0);
    if (v != "hole") apply(1, 0, 0);
    apply(2, 1, 1);
    apply(2, 0, 1);
    if (v != "cond_hole") apply(2, 1, 0);
    if (v != "line_gran") repeat (v == "tog_hole" ? 2 : 4) apply(3, 0, 0);
    apply(0, 1, 1);
    @(negedge clk);
    done();
    $finish;
  end
endmodule
