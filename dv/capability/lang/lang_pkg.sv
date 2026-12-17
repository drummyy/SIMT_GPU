// Capability probe: package for the language probe (lang_probe.sv).
package lang_pkg;
  localparam int BASE = 3;
  function automatic int add_base(int x);
    return x + BASE;
  endfunction

  typedef enum logic [1:0] {
    IDLE,
    RUN,
    DONE
  } state_e;

  typedef struct packed {
    logic [3:0] hi;
    logic [3:0] lo;
  } nib_t;

  typedef union packed {
    logic [7:0] b;
    nib_t n;
  } nib_u_t;

  // Parameterized class with a type parameter.
  class box #(
      type T = int,
      int  N = 4
  );
    T q[$];
    function void fill(T start);
      for (int i = 0; i < N; i++) q.push_back(start + T'(i));
    endfunction
    function int total();
      int s = 0;
      foreach (q[i]) s += int'(q[i]);
      return s;
    endfunction
  endclass

  // Polymorphism and static members.
  class shape;
    static int n_made = 0;
    function new();
      n_made++;
    endfunction
    virtual function int area();
      return 0;
    endfunction
  endclass

  class rect extends shape;
    int w, h;
    function new(int w_i, int h_i);
      super.new();
      w = w_i;
      h = h_i;
    endfunction
    virtual function int area();
      return w * h;
    endfunction
  endclass

  class square extends rect;
    function new(int s);
      super.new(s, s);
    endfunction
    virtual function int area();
      return super.area() + 0;
    endfunction
  endclass

  // Interface class (IEEE 1800-2012 8.26).
  interface class has_id;
    pure virtual function int id();
  endclass

  class tagged_item implements has_id;
    int v;
    function new(int v_i);
      v = v_i;
    endfunction
    virtual function int id();
      return v * 10;
    endfunction
  endclass
endpackage
