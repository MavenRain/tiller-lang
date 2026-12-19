monoid Join:={0  1,1 1}
def Flag:Type:=quot(cell{low=>0,raise arity 1=>1}where{raise raise=raise})by (Join)
def low:Flag:=make (Flag) low
def raise:Flag->Flag:=make Flag raise
def Box:Type:=quot(cocell{get:(Flag)})by Depth 1
def v:Box:=pack (Box){get=>((raise low))}
def get:Box->Flag:=observe Box{get}
def back:Flag->Flag:=fold Flag (Flag){low=>(low),raise=>raise}
def same:Path Flag(back(get v))(raise low):=refl
