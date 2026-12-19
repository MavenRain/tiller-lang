def mirror : Flag := display
def copy : Flag -> Flag := fun (y : Flag) => y
def aliasChoice : Flag := forward dark
def separate : Flag := aliasChoice
def under : Flag -> Flag := fun (choice : Flag) => choice
def globalUse : Flag -> Flag := fun (renamed : Flag) => choice
def named : Type := quot (cocell {choice : Flag}) by Depth 1
def wrapped : named := pack named {choice => dark}
def projection : named -> Flag := observe named {choice}
