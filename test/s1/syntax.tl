-- Both signatures and an applied observer
def  Parity:Type:=quot(cell{even,odd})by Toggle
def Tape : Type := quot (cell {tick : Fin N, reset}) by Sat N
def View:Type := quot(cocell{past:Parity,future:Parity, at: Index -> Parity})by Depth One
def blank: Type := quot(cell{})by Unit
def project:(A->B)->A->B:=fun (read:A->B)=>fun(x:A)=>read x
def grouped: (A)->(B->C) :=(fun(u:A)=>fun(v:B)=>((join u) (select v)))
def nested:Path (Path A x x) refl refl:=refl
def partial : F (quot (cell {x}) by M) := (fun(a:A)=>a) (f (g z))
def Pathway : Quoted := (f (fun(x : A) => x)) (A -> B)
