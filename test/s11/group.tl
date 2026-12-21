-- Grouping cannot change the meaning of a cubical form.
def tick:Tw[((2))]:=left[(i0)]
def turn : Path (Tw [2]) (swap[(tick)]) (right[i0]) :=refl
def test boundary : (A:Type)->(x:A)-> Path A (unglue[(A)]{(i0)=i0=>(idEquiv[A])} (glue[A]{i0=(i0)=>(idEquiv[A]):(x)} (x))) x:=fun(A:Type)=>fun(x:A)=>refl
