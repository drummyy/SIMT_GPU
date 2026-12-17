// Capability probe: stand-in "DUT" for the SVA probe. Only its ports matter:
// sva_dut_sva.sv binds a checker to them, as DV binds checkers to RTL ports
// named in the spec. q is d registered (inj flips q for one cycle, so the
// $past check can be made to fail); every other port is an input driven by
// the testbench.
module sva_dut (
    input  logic       clk,
    input  logic       rst_n,
    input  logic       a,
    input  logic       b,
    input  logic       c,
    input  logic       req,
    input  logic       gnt,
    input  logic       start,
    input  logic       ack,
    input  logic       go,
    input  logic       busy,
    input  logic       fin,
    input  logic       hold,
    input  logic       inj,
    input  logic [7:0] d,
    output logic [7:0] q
);
  always_ff @(posedge clk) q <= d ^ {8{inj}};
endmodule
