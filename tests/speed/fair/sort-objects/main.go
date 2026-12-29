// Sorts 400,000 people by a number, and then the first list again by a text.
package main

import (
	"cmp"
	"fmt"
	"slices"
	"strconv"
	"strings"
)

const size = 400000

type Person struct {
	id, score int
	name      string
}

func check(list []Person) int {
	sum := 0
	for i := range list {
		sum += list[i].id % 1000 * (i % 1000)
	}
	return sum
}

func main() {
	people := make([]Person, 0, size)
	x := 42
	for i := 0; i < size; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		people = append(people, Person{i, x, "n" + strconv.Itoa(x)})
	}
	byScore := slices.Clone(people)
	byName := slices.Clone(people)
	slices.SortFunc(byScore, func(a, b Person) int { return cmp.Compare(a.score, b.score) })
	slices.SortFunc(byName, func(a, b Person) int { return strings.Compare(a.name, b.name) })
	fmt.Println(check(byScore), byScore[0].name, check(byName), byName[0].name)
}
