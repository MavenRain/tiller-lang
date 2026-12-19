-- comments within a Pi and a tube
def  app: (X:Type)->(u:I->X)->(i : I) ->PathP(fun(j:I)=>X)(u i0) (u i1):=
fun(X:Type)=>fun(u:I->X)=>fun(i:I)=>fun(j:I)=>hcomp X{(i)=i1 -- side
=> fun(k:I)=>u (j)} (u j)
