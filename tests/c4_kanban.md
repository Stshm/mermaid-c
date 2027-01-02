# C4 and Kanban viewer fixtures

```mermaid
C4Context
title Context
accTitle: Accessible
accDescr: Description
Person(a,"A")
System(b,"B")
SystemDb_Ext(c,"C")
Enterprise_Boundary(e,"E") {
System_Boundary(s,"S") {
Person(p,"P")
}
}
Rel(e,s,"uses")
Rel(s,p,"uses")
```

```mermaid
C4Container
Person(a,"A")
Rel(a,c,"uses")
System_Boundary(b,"B") {
Container(c,"C, x","Tech","Desc")
}
UpdateElementStyle(c,#fff,$fontColor=#000)
```

```mermaid
C4Component
Person(a,"A")
Container_Boundary(b,"B") {
Component(c,"C","Tech","Desc")
ComponentDb(d,"D")
ComponentQueue(q,"Q")
Component_Ext(e,"E")
}
BiRel(a,c,"uses")
Rel(a,c,"uses")
UpdateRelStyle(a,c,$textColor=#000)
```

```mermaid
C4Dynamic
Person(a,"A")
System(b,"B")
System(c,"C")
System(d,"D")
RelIndex(2,a,b,"x")
RelIndex(1,b,a,"y")
Rel_Up(a,b,"up")
Rel_Down(b,a,"down")
Rel_U(a,c,"up")
Rel_D(c,a,"down")
Rel_L(a,d,"left")
Rel_R(d,a,"right")
```

```mermaid
C4Deployment
Person(a,"A")
Deployment_Node(n,"N","Type","Desc") {
  Node_L(l,"L")
  Node_R(r,"R")
}
Rel_Back(a,n,"back")
UpdateLayoutConfig($c4ShapeInRow=2)
```
```mermaid
kanban
Backlog
  task[Write]@{ priority: High }
  task2[Draft]
[Doing]
  review[Review]
Done
```

```mermaid
---
ticketBaseUrl: https://x/
---
kanban
todo[]@{ icon: book }
  c[]@{ assigned: "A", ticket: T1, priority: Very High }
  d[]@{ assigned: "B", ticket: "", priority: Low }
  e[]@{ assigned: "A, B: } %% C", ticket: "", priority: Low }
```

```mermaid
kanban
  todo[未着手]
	task[A]@{ priority: Low }
  %% comment
    task2[🚀]@{ priority: Very Low }
  done[完了]
    task[A]@{ priority: High }
  doing[進行中]
    task[C]@{ priority: Medium }
```
