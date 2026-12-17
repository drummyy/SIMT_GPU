// Capability probe (must be rejected): a DPI import whose result is a packed
// array. IEEE 1800-2017 35.5.5 allows only small scalar result types;
// xvlog only warns, and xelab then fails compiling its generated C code.
module cf_dpi_packed_ret;
  import "DPI-C" function bit [31:0] c_packed_ret(input int x);
  initial $display("%0d", c_packed_ret(1));
endmodule
