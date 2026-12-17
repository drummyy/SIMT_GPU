// Capability probe (must be rejected by xsim 2025.2): the unique constraint
// (IEEE 1800-2017 18.5.5).
module cf_unique;
  class c;
    rand bit [3:0] uq[4];
    constraint uq_c {unique {uq};}
  endclass
  initial begin
    c o;
    o = new();
    if (!o.randomize()) $error("randomize failed");
  end
endmodule
