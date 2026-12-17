// Capability probe: stand-in DUT for the UVM probe; registers its input
// for one cycle.
module cap_uvm_dut (
    cap_uvm_if.dut bus
);
  always_ff @(posedge bus.clk) begin
    if (!bus.rst_n) begin
      bus.out_valid <= 1'b0;
      bus.out_data  <= 8'h00;
    end else begin
      bus.out_valid <= bus.in_valid;
      bus.out_data  <= bus.in_data;
    end
  end
endmodule
