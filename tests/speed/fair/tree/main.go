// A sorted tree: 300,000 random keys go in, then 600,000 keys are looked for. Half of them are there.
package main

import "fmt"

const size = 300000

type Node struct {
	key         int
	left, right *Node
}

func insert(at *Node, key int) {
	for {
		side := &at.right
		if key < at.key {
			side = &at.left
		}
		if *side == nil {
			*side = &Node{key: key}
			return
		}
		at = *side
	}
}

// Below 0 when the key is not there.
func stepsTo(at *Node, key int) int {
	steps := 0
	for at != nil {
		steps++
		if at.key == key {
			return steps
		}
		if key < at.key {
			at = at.left
		} else {
			at = at.right
		}
	}
	return -steps
}

func height(at *Node) int {
	if at == nil {
		return 0
	}
	return 1 + max(height(at.left), height(at.right))
}

func next(x int) int { return (x*1103515245 + 12345) % 2147483648 }

func main() {
	x := next(42)
	root := &Node{key: x}
	for i := 2; i <= size; i++ {
		x = next(x)
		insert(root, x)
	}
	found, steps := 0, 0
	x = 42
	for i := 1; i <= size*2; i++ {
		x = next(x)
		n := stepsTo(root, x)
		if n > 0 {
			found++
			steps += n
		} else {
			steps -= n
		}
	}
	fmt.Println(found, steps, height(root))
}
