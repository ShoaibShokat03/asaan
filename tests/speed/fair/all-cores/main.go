// Finds the prime numbers up to 2 million on several cores, in 40 parts. The first word says how many cores, 4 without it.
package main

import (
	"fmt"
	"os"
	"runtime"
	"strconv"
	"sync"
)

const parts, partSize = 40, 50000

type Found struct{ count, sum int }

func work(part int) Found {
	found := Found{}
	for n := part*partSize + 1; n <= (part+1)*partSize; n++ {
		isPrime := n > 1
		for d := 2; d*d <= n; d++ {
			if n%d == 0 {
				isPrime = false
				break
			}
		}
		if isPrime {
			found.count++
			found.sum += n
		}
	}
	return found
}

func main() {
	cores := 4
	if len(os.Args) > 1 {
		n, err := strconv.Atoi(os.Args[1])
		if err != nil {
			panic(err)
		}
		cores = n
	}
	runtime.GOMAXPROCS(cores)
	var results [parts]Found
	next := make(chan int, parts)
	for part := 0; part < parts; part++ {
		next <- part
	}
	close(next)
	var group sync.WaitGroup
	for i := 0; i < cores; i++ {
		group.Add(1)
		go func() {
			defer group.Done()
			for part := range next {
				results[part] = work(part)
			}
		}()
	}
	group.Wait()
	all := Found{}
	for _, found := range results {
		all.count += found.count
		all.sum += found.sum
	}
	fmt.Println(all.count, all.sum)
}
