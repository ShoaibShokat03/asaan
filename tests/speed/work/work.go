// The work without the web. WORK picks the part and N its size, as in the other languages.
package main

import (
	"encoding/json"
	"fmt"
	"os"
	"slices"
	"strconv"
	"strings"
)

func primes(n int) string {
	count, sum := 0, 0
	for i := 2; i <= n; i++ {
		isPrime := true
		for d := 2; d*d <= i; d++ {
			if i%d == 0 {
				isPrime = false
				break
			}
		}
		if isPrime {
			count++
			sum += i
		}
	}
	return fmt.Sprint(count, sum)
}

func words(n int) string {
	x := 42
	var b strings.Builder
	for i := 0; i < n; i++ {
		x = x * 16807 % 2147483647
		if i > 0 {
			b.WriteByte(' ')
		}
		b.WriteByte('w')
		b.WriteString(strconv.Itoa(x % 5000))
	}
	text := b.String()
	counts := map[string]int{}
	for _, word := range strings.Split(text, " ") {
		counts[word]++
	}
	return fmt.Sprint(len(text), len(counts), counts["w7"])
}

func sorting(n int) string {
	x, sum := 42, 0
	list := []int{}
	for i := 0; i < n; i++ {
		x = x * 16807 % 2147483647
		list = append(list, x)
	}
	slices.Sort(list)
	for i, item := range list {
		sum += item % 1000 * (i % 1000)
	}
	return fmt.Sprint(list[0], list[n-1], sum)
}

type Node struct{ left, right *Node }

func tree(depth int) *Node {
	if depth == 0 {
		return &Node{}
	}
	return &Node{tree(depth - 1), tree(depth - 1)}
}
func countNodes(node *Node) int {
	count := 1
	if node.left != nil {
		count += countNodes(node.left)
	}
	if node.right != nil {
		count += countNodes(node.right)
	}
	return count
}
func objects(n int) string {
	sum := 0
	for i := 0; i < n; i++ {
		sum += countNodes(tree(14))
	}
	return fmt.Sprint(sum)
}

// Not every language here has a square root built in, so all of them use this one.
func root(x float64) float64 {
	r := x/2 + 0.5
	for i := 0; i < 12; i++ {
		r = (r + x/r) / 2
	}
	return r
}

type Body struct{ x, y, z, vx, vy, vz, mass float64 }

func energy(bodies []*Body) float64 {
	e := 0.0
	for i, a := range bodies {
		e += 0.5 * a.mass * (a.vx*a.vx + a.vy*a.vy + a.vz*a.vz)
		for _, b := range bodies[i+1:] {
			dx, dy, dz := a.x-b.x, a.y-b.y, a.z-b.z
			e -= a.mass * b.mass / root(dx*dx+dy*dy+dz*dz)
		}
	}
	return e
}
func nbody(n int) string {
	bodies := []*Body{
		{0, 0, 0, 0, 0, 0, 39.5},
		{4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037},
		{8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011},
		{12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017},
		{15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002},
	}
	for step := 0; step < n; step++ {
		for i, a := range bodies {
			for _, b := range bodies[i+1:] {
				dx, dy, dz := a.x-b.x, a.y-b.y, a.z-b.z
				square := dx*dx + dy*dy + dz*dz
				force := 0.01 / (square * root(square))
				a.vx -= dx * b.mass * force
				a.vy -= dy * b.mass * force
				a.vz -= dz * b.mass * force
				b.vx += dx * a.mass * force
				b.vy += dy * a.mass * force
				b.vz += dz * a.mass * force
			}
		}
		for _, a := range bodies {
			a.x += 0.01 * a.vx
			a.y += 0.01 * a.vy
			a.z += 0.01 * a.vz
		}
	}
	return fmt.Sprint(int64(energy(bodies) * 1000000000.0))
}

type Item struct {
	Id    int      `json:"id"`
	Name  string   `json:"name"`
	Price float64  `json:"price"`
	Tags  []string `json:"tags"`
}

func jsonWork(n int) string {
	items := []Item{}
	for i := 1; i <= n; i++ {
		items = append(items, Item{i, "item " + strconv.Itoa(i), float64(i) + 0.5, []string{"a" + strconv.Itoa(i%10), "b"}})
	}
	text, err := json.Marshal(items)
	if err != nil {
		panic(err)
	}
	var back []Item
	if err := json.Unmarshal(text, &back); err != nil {
		panic(err)
	}
	ids, price, tags := 0, 0.0, 0
	for _, item := range back {
		ids += item.Id
		price += item.Price
		tags += len(item.Tags) + len(item.Name)
	}
	return fmt.Sprint(len(text), ids, int64(price), tags)
}

func main() {
	n, err := strconv.Atoi(os.Getenv("N"))
	if err != nil {
		n = 10
	}
	work := map[string]func(int) string{"primes": primes, "words": words, "sort": sorting, "objects": objects, "nbody": nbody, "json": jsonWork}
	name := os.Getenv("WORK")
	if name == "" {
		name = "primes"
	}
	fmt.Println(work[name](n))
}
