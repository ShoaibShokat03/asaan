// Makes JSON text from 200,000 orders, reads it, keeps the paid ones with tea and a high total, and makes JSON text from those.
package main

import (
	"encoding/json"
	"fmt"
	"slices"
)

type order struct {
	Id       int      `json:"id"`
	Customer string   `json:"customer"`
	City     string   `json:"city"`
	Total    int      `json:"total"`
	Paid     bool     `json:"paid"`
	Items    []string `json:"items"`
}

func makeOrders() []order {
	cities := []string{"Lahore", "Karachi", "Quetta", "Multan", "Peshawar"}
	goods := []string{"tea", "bread", "milk", "rice", "sugar", "salt", "eggs", "soap"}
	var orders []order
	x := 42
	for i := 1; i <= 200000; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		r := x >> 8
		var items []string
		for k := 0; k <= r%4; k++ {
			items = append(items, goods[(r/4+k*3)%8])
		}
		orders = append(orders, order{i, fmt.Sprint("Customer ", r%1000), cities[r%5], r % 100000, r%3 != 0, items})
	}
	return orders
}

func main() {
	text, err := json.Marshal(makeOrders())
	if err != nil {
		panic(err)
	}
	var orders, chosen []order
	if err := json.Unmarshal(text, &orders); err != nil {
		panic(err)
	}
	total := 0
	for _, o := range orders {
		if o.Paid && o.Total >= 50000 && slices.Contains(o.Items, "tea") {
			chosen = append(chosen, o)
			total += o.Total
		}
	}
	result, err := json.Marshal(chosen)
	if err != nil {
		panic(err)
	}
	fmt.Println(len(text), len(orders), len(chosen), total, len(result))
}
