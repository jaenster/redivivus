#include "pch.h"
#include "Key.h"











static void SetNum(Key::Num& num, unsigned size, const unsigned char* data)
{
    num.m_size = size;
    num.m_data = new unsigned char[num.m_size];
    memcpy(num.m_data, data, num.m_size);
}


static bool LoadNum(Key::Num& num, FILE* file, const char* name, bool optional)
{


    if (fread(&num.m_size, sizeof(num.m_size), 1, file) != 1 || num.m_size > 0x4000)
    {
        if (!optional)
            blz::cerr << "Could not read " << name << " size" << blz::endl;
        return false;
    }


    num.m_data = new unsigned char[num.m_size];
    if (fread(num.m_data, num.m_size, 1, file) != 1)
    {
        if (!optional)
            blz::cerr << "Could not read " << name << " from" << blz::endl;
        return false;
    }

    return true;
}


static bool SaveNum(Key::Num& num, FILE* file, const char* name)
{


    if (fwrite(&num.m_size, sizeof(num.m_size), 1, file) == 1 && fwrite(num.m_data, num.m_size, 1, file) == 1)
    {
        return true;
    }
    else
    {
        return false;
    }
}


static void DumpNum(Key::Num& num, const char* name)
{
    blz::cout << name << ": ";
    for (unsigned i = 0; i < num.m_size; ++i)
    {
        blz::cout << "0123456789ABCDEF"[num.m_data[i] >> 4];
        blz::cout << "0123456789ABCDEF"[num.m_data[i] & 0xF];
    }
    blz::cout << blz::endl;
}



Key::Key()
{
}




Key::Key(unsigned modulusSize, const unsigned char* modulus, unsigned privExponentSize,
         const unsigned char* privExponent, unsigned pubExponentSize, const unsigned char* pubExponent)
{
    SetNum(m_modulus, modulusSize, modulus);
    SetNum(m_privExponent, privExponentSize, privExponent);
    SetNum(m_pubExponent, pubExponentSize, pubExponent);
}


Key::~Key()
{
}


bool Key::Load(const char* filename)
{


    FILE* file = fopen(filename, "rb");
    if (!file)
    {
        blz::cerr << "Could not open key from " << filename << blz::endl;
        return false;
    }

    bool success = LoadNum(m_modulus, file, "modulus", false) && LoadNum(m_privExponent, file, "private exponent", false);

    bool hasPrivKey = false;
    if (success) {
        hasPrivKey = LoadNum(m_pubExponent, file, "public exponent", true);
        if (!hasPrivKey) {
            SetNum(m_pubExponent, m_privExponent.m_size, m_privExponent.m_data);
            SetNum(m_privExponent, 0, m_privExponent.m_data);
        }

        fclose(file);
        return true;
    }
    else
    {
        fclose(file);
        blz::cerr << "Failed to load key" << blz::endl;
        return false;
    }


}


bool Key::Save(const char* filename)
{
    blz::cout << "Saving key to " << filename << blz::endl;
    FILE* file = fopen(filename, "wb");

    if (!file)
    {
        blz::cerr << "Could not open file" << blz::endl;
        return false;
    }



    if (SaveNum(m_modulus, file, "modulus") && SaveNum(m_privExponent, file, "private exponent") && SaveNum(m_pubExponent, file, "public exponent"))
    {
        fclose(file);
        return true;
    }
    else
    {
        fclose(file);
        blz::cerr << "Failed to save key" << blz::endl;
        return false;
    }
}


bool Key::SavePublic(const char* filename)
{
    blz::cout << "Saving public key to " << filename << blz::endl;
    FILE* file = fopen(filename, "wb");

    if (!file)
    {
        blz::cerr << "Could not open file" << blz::endl;
        return false;
    }


    if (SaveNum(m_modulus, file, "modulus") && SaveNum(m_pubExponent, file, "public exponent"))
    {
        fclose(file);
        return true;
    }
    else
    {
        fclose(file);
        blz::cerr << "Failed to save public key" << blz::endl;
        return false;
    }
}


void Key::Dump()
{
    DumpNum(m_modulus, "modulus");
    DumpNum(m_privExponent, "private exponent");
    DumpNum(m_pubExponent, "public exponent");
    blz::cout << blz::endl;
}
