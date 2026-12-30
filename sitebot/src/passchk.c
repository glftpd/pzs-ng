/*
 * taken from project-zs-ng, thx ripped back from glftp2 rc3 :)
 */

#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <pwd.h>
#include <string.h>
#include <stdlib.h>

/*#include <paths.h>*/
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <openssl/hmac.h>

#define FTPD_GLFTPD 0x01
#define FTPD_CUFTPD 0x02

extern char    *crypt(const char *key, const char *salt);

struct passwd *fgetpwent(FILE *);
int pbkdf2(const unsigned char *, unsigned int, unsigned int, unsigned char *, unsigned long long);
int pw_encrypt(const unsigned char *, char *);
int pw_encrypt_new(const unsigned char *, unsigned char *, char *);
struct passwd *get_cuftpd_passwd(FILE *);
struct passwd *get_passwd(FILE *, int);

#define SHA_SALT_LEN 4

struct passwd	pwd;

#ifndef  __USE_SVID
struct passwd *
fgetpwent(FILE * fp)
{
	char           *data[10], tmp;
	int		charcnt    [10], fieldcnt = 0, varsize = 0, n;
	struct passwd  *ret = NULL;

	charcnt[0] = 0;
	data[0] = NULL;

	while (fread(&tmp, 1, 1, fp) > 0) {
		charcnt[fieldcnt]++;

		if (varsize < charcnt[fieldcnt]) {
			varsize += 20;
			char *nb = realloc(data[fieldcnt], varsize);

			if (nb == NULL)
				goto out;
			data[fieldcnt] = nb;
		}
		if (tmp == '\n') {
			data[fieldcnt][charcnt[fieldcnt] - 1] = 0;
			break;
		} else if (tmp == ':' && fieldcnt < 9) {	/* a 10th ':' stays in the last field */
			data[fieldcnt][charcnt[fieldcnt] - 1] = 0;
			fieldcnt++;
			charcnt[fieldcnt] = varsize = 0;
			data[fieldcnt] = NULL;
		} else {
			data[fieldcnt][charcnt[fieldcnt] - 1] = tmp;
		}
	}

	/* a passwd line has 7 fields; name, passwd and gecos are ':'-terminated */
	if (fieldcnt == 6) {
		pwd.pw_name = strdup(data[0]);
		pwd.pw_passwd = strdup(data[1]);
		pwd.pw_gecos = strdup(data[4]);
		if (pwd.pw_name && pwd.pw_passwd && pwd.pw_gecos)
			ret = &pwd;
	}
out:
	for (n = 0; n <= fieldcnt; n++)
		free(data[n]);
	return ret;
}
#endif

/* see http://lists.jammed.com/secprog/2002/11/0008.html for info */
#define HLEN (20)		/* Using SHA-1 */

int
pbkdf2(const unsigned char *pw, unsigned int pwlen,
       unsigned int ic, unsigned char *dk, unsigned long long dklen)
{
	unsigned long	l, r, i, j;
	unsigned char	txt[5], hash[HLEN * 2], tmp[HLEN], *p =
	dk,            *lhix, *hix, *swap;
	unsigned short	k;
	unsigned int	outlen;

	if (dklen > ((((unsigned long long)1) << 32) - 1) * HLEN) {
		/* TODO: Call an error handler. */
		return 1;
	}
	l = dklen / HLEN;
	r = dklen % HLEN;

	for (i = 1; i <= l; i++) {
		sprintf((char *)txt, "%04u", (unsigned int)(i % 10000));	/* always 4 digits: i is 1 or 2 */
		HMAC(EVP_sha1(), pw, pwlen, txt, 4, hash, &outlen);
		lhix = hash;
		hix = hash + HLEN;
		for (k = 0; k < HLEN; k++) {
			tmp[k] = hash[k];
		}
		for (j = 1; j < ic; j++) {
			HMAC(EVP_sha1(), pw, pwlen, lhix, HLEN, hix, &outlen);
			for (k = 0; k < HLEN; k++) {
				tmp[k] ^= hix[k];
			}
			swap = hix;
			hix = lhix;
			lhix = swap;
		}
		for (k = 0; k < HLEN; k++) {
			*p++ = tmp[k];
		}
	}
	if (r) {
		sprintf((char *)txt, "%04u", (unsigned int)(i % 10000));	/* always 4 digits: i is 1 or 2 */
		HMAC(EVP_sha1(), pw, pwlen, txt, 4, hash, &outlen);
		lhix = hash;
		hix = hash + HLEN;
		for (k = 0; k < HLEN; k++) {
			tmp[k] = hash[k];
		}
		for (j = 1; j < ic; j++) {
			HMAC(EVP_sha1(), pw, pwlen, lhix, HLEN, hix, &outlen);
			for (k = 0; k < HLEN; k++) {
				tmp[k] ^= hix[k];
			}
			swap = hix;
			hix = lhix;
			lhix = swap;
		}
		for (k = 0; k < r; k++) {
			*p++ = tmp[k];
		}
	}
	return 0;
}

int
pw_encrypt(const unsigned char *pw_pwd, char *digest)
{
	unsigned char	md[SHA_DIGEST_LENGTH];
	int		mdlen = SHA_DIGEST_LENGTH, i;

	/* see pbe.c for info, 100x multihash */
	pbkdf2(pw_pwd, (int)strlen((char *)pw_pwd), 100, md, SHA_DIGEST_LENGTH);

	for (i = 0; i < mdlen; i++) {
		sprintf(digest, "%02x", md[i]);
		digest += 2;
	}
	/* fix the last /0 !!! */
	*digest = '\0';
	return 1;
}

int
pw_encrypt_new(const unsigned char *pw_pwd, unsigned char *encryp, char *digest)
{
	unsigned char	hexconvert[3];
	unsigned char  *salt;
	int		i;
	unsigned char	md[SHA_DIGEST_LENGTH];
	int		mdlen = SHA_DIGEST_LENGTH;

	unsigned char	real_salt[SHA_SALT_LEN + 1];

	bzero(hexconvert, sizeof(hexconvert));

	salt = encryp;
	salt++;
	for (i = 0; i < SHA_SALT_LEN; i++) {
		hexconvert[0] = (*salt);
		salt++;
		hexconvert[1] = (*salt);
		salt++;
		real_salt[i] = strtol((char *)hexconvert, NULL, 16);
	}

	PKCS5_PBKDF2_HMAC_SHA1((char *)pw_pwd, (int)strlen((char *)pw_pwd), real_salt, SHA_SALT_LEN, 100,
			       mdlen, md);

	*digest = '$';
	digest++;
	for (i = 0; i < SHA_SALT_LEN; i++) {
		sprintf(digest, "%02x", real_salt[i]);
		digest += 2;
	}
	*digest = '$';
	digest++;
	for (i = 0; i < mdlen; i++) {
		sprintf(digest, "%02x", md[i]);
		digest += 2;
	}
	/* fix the last /0 !!! */
	*digest = '\0';

	return 0;
}

struct passwd *
get_cuftpd_passwd(FILE * fp)
{
	char *data = 0, *value, tmp;
	int  length = 0, varsize = 0, check = 0;

	while (fread(&tmp, 1, 1, fp) > 0) {
		length++;

		if (varsize < length) {
			varsize += 20;
			if ((data = realloc(data, varsize)) == NULL)
				return NULL;
		}

		if (tmp == '\n' || tmp == '\r') {
			data[length-1] = '\0';
			if (length > 1 && (value = strstr(data, "=")) != NULL) {
				value[0] = '\0';
				value++;
				if (strcasecmp(data, "username") == 0) {
					if ((pwd.pw_name = strdup(value)) != NULL)
						check |= 0x01;
				} else if (strcasecmp(data, "password") == 0) {
					if ((pwd.pw_passwd = strdup(value)) != NULL)
						check |= 0x02;
				}
				/* printf("data: %s value: %s\n", data, value); */
			}

			free(data);
			data = NULL;
			length = varsize = 0;
		} else {
			data[length-1] = tmp;
		}
	}

	free(data);
	if (check != 0x03)
		return NULL;

	return &pwd;
}

struct passwd *
get_passwd(FILE * fp, int ftpd)
{
	struct passwd *buf;

	if (ftpd == FTPD_CUFTPD) {
		buf = get_cuftpd_passwd(fp);
	} else { /* glftpd */
		buf = fgetpwent(fp);
	}

	return buf;
}

static int
consttime_streq(const char *a, const char *b)
{
	size_t la = strlen(a), lb = strlen(b), i;
	volatile unsigned char diff = 0;

	if (la != lb)
		return 0;
	for (i = 0; i < la; i++)
		diff |= (unsigned char)(a[i] ^ b[i]);
	return diff == 0;
}

int
main(int argc, char *argv[])
{
	FILE           *fp;
	struct passwd  *buf;

	int            ftpd, z = 0;
	size_t         filelen;
	char           *crypted;
	char           salt      [3];
	char           *filename;

	if (argc > 1 && strcmp(argv[1], "-c") == 0) {
		z = 1;
		ftpd = FTPD_CUFTPD;
	} else {
		ftpd = FTPD_GLFTPD;
	}

	if (argc == 4 && ftpd == FTPD_GLFTPD) {
		if ((fp = fopen(argv[3], "r")) == NULL) {
			printf("Ooops, couldn\'t open your passwd file.\n");
			printf("Looks like you didnt specify a correct path.\n");
			return 1;
		}
	} else if (argc == 5 && ftpd == FTPD_CUFTPD) {
		if (!argv[2][0] || !strcmp(argv[2], ".") || !strcmp(argv[2], "..") ||
		    strchr(argv[2], '/') != NULL) {
			printf("Ooops, invalid username.\n");
			return 1;
		}
		filelen = strlen(argv[2]) + strlen(argv[4]) + 2;
		filename = malloc(filelen);
		if (!filename) {
			printf("Ooops, out of memory.\n");
			return 1;
		}
		snprintf(filename, filelen, "%s/%s", argv[4], argv[2]);
		fp = fopen(filename, "r");
		free(filename);
		if (fp == NULL) {
			printf("Ooops, couldn\'t open the user file.\n");
			printf("Looks like you didnt specify a correct user or path.\n");
			return 1;
		}
	} else {
		printf("Usage: %s <user> <pass> <passwdfile>\n", argv[0]);
		printf("       %s -c <user> <pass> <userfilepath>\n", argv[0]);
		return 1;
	}

	while ((buf = get_passwd(fp, ftpd)) != NULL) {
		if (strcmp(buf->pw_name, argv[z+1]))
			continue;

		if ((int)strlen(buf->pw_passwd) == 13) {
			memcpy(salt, buf->pw_passwd, 2);
			salt[2] = '\0';
			crypted = crypt(argv[z+2], salt);
			if (crypted == NULL) {
				printf("NOMATCH\n");
				fclose(fp);
				return 0;
			}
		} else if ((int)strlen(buf->pw_passwd) == SHA_DIGEST_LENGTH * 2) {
			crypted = malloc(SHA_DIGEST_LENGTH * 2 + 1);
			if (!crypted) {
				printf
					("Ooops, couldn't allocate %d bytes of memory for hash.\n",
					 (SHA_DIGEST_LENGTH * 2 + 1));
				fclose(fp);
				return 1;
			}
			pw_encrypt((unsigned char *)argv[z+2], crypted);
		} else if ((int)strlen(buf->pw_passwd) == 50) {
			crypted = malloc(51);
			if (!crypted) {
				printf
					("Ooops, couldn't allocate %d bytes of memory for hash.\n",
					 51);
				fclose(fp);
				return 1;
			}
			pw_encrypt_new((unsigned char *)argv[z+2], (unsigned char *)buf->pw_passwd,
					crypted);
		} else {
			printf
				("Ooops, password is of invalid length! (not gl1 nor gl2).\n");
			fclose(fp);
			return 1;
		}

		/* printf("%s %s\n",buf->pw_passwd, crypted); */

		if (consttime_streq(buf->pw_passwd, crypted)) {
			printf("MATCH\n");
		} else {
			printf("NOMATCH\n");
		}
		fclose(fp);
		return 0;
	}
	printf("No such user in passwd file!\n");
	return 0;
}
