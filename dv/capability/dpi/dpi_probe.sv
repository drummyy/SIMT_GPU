// Capability probe: DPI-C with a C++ model (dpi_model.cpp). Every C result
// is compared on the SystemVerilog side against a value computed here.
//
// Variants (+CAP_VARIANT=):
//   pass   the model is correct: every comparison passes
//   wrongc c_set_bug(1) makes every model function off by one: every
//          comparison (11) must fail
module dpi_probe;
  import cap_pkg::*;

  import "DPI-C" function void c_set_bug(input int bug);
  import "DPI-C" function int c_add(
    input int a,
    input int b
  );
  import "DPI-C" function void c_mix(
    input  bit [31:0] x,
    output bit [31:0] y
  );
  import "DPI-C" function longint c_mul64(
    input longint a,
    input longint b
  );
  import "DPI-C" function int c_strlen(input string s);
  import "DPI-C" function string c_greet(input string name);
  import "DPI-C" function int c_sum(input int arr[]);
  import "DPI-C" function void c_fill(output int arr[]);
  import "DPI-C" function int c_size(input int arr[]);
  import "DPI-C" context function int c_call_back(input int x);
  import "DPI-C" context task c_task_wait(input int n);

  export "DPI-C" function sv_scale;
  export "DPI-C" task sv_wait_cycles;

  logic clk = 0;
  always #5 clk = ~clk;

  function automatic int sv_scale(input int x);
    return 3 * x;
  endfunction

  task automatic sv_wait_cycles(input int n);
    repeat (n) @(posedge clk);
  endtask

  // Reference for c_mix, written independently in SystemVerilog.
  function automatic bit [31:0] mix_ref(bit [31:0] v);
    v = v ^ (v >> 13);
    v = v * 32'h5bd1e995;
    v = v ^ (v >> 15);
    return v;
  endfunction

  initial begin
    string v;
    int dyn[];
    int fixed_arr[5];
    int sum_ref;
    time t0;
    longint p;
    bit [31:0] y;

    v = variant();
    $display("CAP_INFO probe=dpi variant=%s", v);
    c_set_bug(v == "wrongc");

    check_int("c_add", 7 - 3, c_add(7, -3));
    check_int("c_add_overflow", 32'sh8000_0000, c_add(32'sh7fff_ffff, 1));
    c_mix(32'hdead_beef, y);
    check_int("c_mix", mix_ref(32'hdead_beef), y);
    p = c_mul64(64'sd3_000_000_000, -64'sd5);
    check_int("c_mul64", -64'sd15_000_000_000, p);
    check_int("c_strlen", 11, c_strlen("capability!"));
    check_str("c_greet", "hello xsim", c_greet("xsim"));

    dyn = new[6];
    sum_ref = 0;
    foreach (dyn[i]) begin
      dyn[i] = 10 * i - 7;
      sum_ref += dyn[i];
    end
    check_int("c_sum_dynamic", sum_ref, c_sum(dyn));
    check_int("c_size_dynamic", 6, c_size(dyn));

    c_fill(fixed_arr);
    sum_ref = 0;
    foreach (fixed_arr[i]) sum_ref += (fixed_arr[i] == i * i) ? 1 : 0;
    check_int("c_fill_fixed_elements_ok", 5, sum_ref);

    check_int("c_call_back", 3 * 14 + 1, c_call_back(14));

    // Context task that consumes simulation time through an exported task:
    // from a falling edge, 4 rising edges take 5 + 3 * 10 = 35 time units.
    @(negedge clk);
    t0 = $time;
    c_task_wait(4);
    check_int("c_task_wait_time", 35, $time - t0);

    done();
    $finish;
  end
endmodule
