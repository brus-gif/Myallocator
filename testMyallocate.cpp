
#include"Myallocator.h"
#include<vector>
#include<iostream>


int main()
{
	std::vector<int, Myallocator<int>>vec;
	for (int i=0;i<100;i++)
	{
		vec.push_back(i);
	}
	for (auto &s:vec)
	{
		std::cout << s << std::endl;
	}
	
	return 0;

}