#base stage
FROM ubuntu:26.04 AS base


RUN DEBIAN_FRONTEND=noninteractive apt-get update -qq && \
	DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends curl \
	bzip2 \
	ca-certificates && \
	rm -rf /var/lib/apt/lists/*

RUN curl -Ls https://micro.mamba.pm/api/micromamba/$(uname)-$(uname -m)/latest | \
	tar -xvj -C /usr/local bin/micromamba


RUN mkdir -p /opt/d3df_g4rt

WORKDIR /opt/d3df_g4rt

COPY docs/dev/base_env.yml ./
RUN micromamba env create -f base_env.yml && \
	#remove datasets but keep the metadata so the subsequent "micromamba update..." doesn't reinstall them, done in the same layer as creating the environment since layers are immutable
	rm -rf /root/.local/share/mamba/envs/g4rt_base/share/Geant4/data/*	&& \ 
	micromamba clean --all --yes && \ 
	rm -rf /root/.local/share/mamba/pkgs/*

COPY core/ ./core

#build dependencies
FROM base AS build-dependencies

COPY docs/dev/build_env.yml ./
RUN micromamba env update -n g4rt_base -f build_env.yml && \
	micromamba clean --all --yes	&& \
	rm -rf /root/.local/share/mamba/pkgs/*



#compilation stage
FROM build-dependencies AS builder

RUN mkdir build/

COPY CMakeLists.txt ./


COPY data/ ./data/
COPY scripts/ ./scripts/
COPY externals/ ./externals/
COPY app/ ./app/


RUN micromamba run -n g4rt_base cmake -S . -B build/
RUN micromamba run -n g4rt_base make -C build/ -j$(nproc)



#Release image
FROM base AS g4rt_release

COPY docs/dev/release_env.yml ./
RUN micromamba env update -n g4rt_base -f release_env.yml && \
	micromamba clean --all --yes	&& \
	rm -rf /root/.local/share/mamba/pkgs/*


RUN mkdir -p  bin/ output/ /mnt/data jobs/ submodules/

COPY --from=builder /opt/d3df_g4rt/build/app/g4rt /opt/d3df_g4rt/build/app/dcm2dat /opt/d3df_g4rt/build/app/tld bin/
COPY data/ data/
COPY submodules/ submodules/


ENTRYPOINT ["micromamba", "run", "-n", "g4rt_base", "bin/g4rt"]


#development image
FROM base AS development

COPY g4rt_env.yml ./ 
RUN mkdir workspace/
RUN micromamba env update -n g4rt_base -f g4rt_env.yml && \
	micromamba clean --all --yes	&& \
	rm -rf /root/.local/share/mamba/pkgs/*

CMD ["bash"]


